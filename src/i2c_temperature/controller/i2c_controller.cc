// Copyright 2022 The Fuchsia Authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "i2c_controller.h"

#include <endian.h>
#include <fidl/fuchsia.component.decl/cpp/wire.h>
#include <lib/driver2/record_cpp.h>

// [START bind_imports]
#include <bind/fuchsia/hardware/i2c/cpp/bind.h>
// [END bind_imports]

#include "constants.h"

namespace i2c_temperature {

namespace {

constexpr uint32_t kStartingTemp = 20;
constexpr uint32_t kTempIncrement = 5;

}  // namespace

zx::status<std::unique_ptr<I2cTemperatureController>> I2cTemperatureController::Start(
    fuchsia_driver_framework::wire::DriverStartArgs& start_args, fdf::UnownedDispatcher dispatcher,
    fidl::WireSharedClient<fuchsia_driver_framework::Node> node, driver::Namespace ns,
    driver::Logger logger) {
  auto driver = std::make_unique<I2cTemperatureController>(
      dispatcher->async_dispatcher(), std::move(node), std::move(ns), std::move(logger));
  auto result = driver->Run(std::move(start_args.outgoing_dir()));
  if (result.is_error()) {
    return result.take_error();
  }

  return zx::ok(std::move(driver));
}

zx::status<> I2cTemperatureController::Run(fidl::ServerEnd<fuchsia_io::Directory> outgoing_dir) {
  temperature_ = kStartingTemp;

  auto service = [this](fidl::ServerEnd<fuchsia_hardware_i2c::Device> server_end) {
    fidl::BindServer(dispatcher_, std::move(server_end), this);
  };

  auto status = outgoing_.AddProtocol<fuchsia_hardware_i2c::Device>(std::move(service));
  if (status.status_value() != ZX_OK) {
    FDF_SLOG(ERROR, "Failed to add protocol", KV("status", status.status_string()));
    return status;
  }

  status = AddChild();
  if (status.status_value() != ZX_OK) {
    return status;
  }

  return outgoing_.Serve(std::move(outgoing_dir));
}

zx::status<> I2cTemperatureController::AddChild() {
  fidl::Arena arena;

  // [START add_child_offer]
  // Offer `fuchsia.hardware.i2c.Device` to the driver that binds to the node.
  auto protocol_offer =
      fuchsia_component_decl::wire::OfferProtocol::Builder(arena)
          .source_name(arena, fidl::DiscoverableProtocolName<fuchsia_hardware_i2c::Device>)
          .target_name(arena, fidl::DiscoverableProtocolName<fuchsia_hardware_i2c::Device>)
          .dependency_type(fuchsia_component_decl::wire::DependencyType::kStrong)
          .Build();
  fuchsia_component_decl::wire::Offer offer =
      fuchsia_component_decl::wire::Offer::WithProtocol(arena, protocol_offer);
  // [END add_child_offer]

  // [START add_child_properties]
  // Set the properties of the node that a driver will bind to.
  auto properties = fidl::VectorView<fuchsia_driver_framework::wire::NodeProperty>(arena, 2);
  properties[0] = fuchsia_driver_framework::wire::NodeProperty::Builder(arena)
                      .key(fuchsia_driver_framework::wire::NodePropertyKey::WithStringValue(
                          arena, bind_fuchsia_hardware_i2c::DEVICE))
                      .value(fuchsia_driver_framework::wire::NodePropertyValue::WithEnumValue(
                          arena, bind_fuchsia_hardware_i2c::DEVICE_ZIRCONTRANSPORT))
                      .Build();
  properties[1] = fuchsia_driver_framework::wire::NodeProperty::Builder(arena)
                      .key(fuchsia_driver_framework::wire::NodePropertyKey::WithIntValue(
                          0x0A02 /* BIND_I2C_ADDRESS */))
                      .value(fuchsia_driver_framework::wire::NodePropertyValue::WithIntValue(0xff))
                      .Build();

  auto args =
      fuchsia_driver_framework::wire::NodeAddArgs::Builder(arena)
          .name(arena, "i2c-child")
          .offers(fidl::VectorView<fuchsia_component_decl::wire::Offer>::FromExternal(&offer, 1))
          .properties(properties)
          .Build();
  // [END add_child_properties]

  // [START add_child_node]
  // Create endpoints of the `NodeController` for the node.
  auto endpoints = fidl::CreateEndpoints<fuchsia_driver_framework::NodeController>();
  if (endpoints.is_error()) {
    FDF_SLOG(ERROR, "Failed to create endpoint", KV("status", endpoints.status_string()));
    return zx::error(endpoints.status_value());
  }

  auto result = node_.sync()->AddChild(args, std::move(endpoints->server), {});
  if (!result.ok()) {
    FDF_SLOG(ERROR, "Failed to add child", KV("status", result.status_string()));
    return zx::error(result.status());
  }
  // [END add_child_node]

  return zx::ok();
}

// Process data transfer WRITE requests. Parse the command from the driver and update:
//   - kSoftResetCommand: Reset internal temperature to initial value
//   - kStartMeasurementCommand: Increment internal temperature value
void I2cTemperatureController::HandleWrite(const fidl::VectorView<uint8_t> write_data) {
  // For simplicity, assume only integer commands from I2cTemperatureDriver.
  if (write_data.count() > 4) {
    return;
  }

  // Convert write data from big-endian to local
  int command;
  std::memcpy(&command, write_data.data(), sizeof(int));
  command = be16toh(command);

  if (command == i2c_temperature::kSoftResetCommand) {
    FDF_SLOG(INFO, "Reset command received");
    temperature_ = kStartingTemp;
  } else if (command == i2c_temperature::kStartMeasurementCommand) {
    FDF_SLOG(INFO, "Measurement command received");
    temperature_ += kTempIncrement;
  } else {
    FDF_SLOG(WARNING, "Received unknown command ", KV("command", command));
  }
}

// Protocol method of `fuchsia.hardware.i2c.Device` to handle data transfer requests.
void I2cTemperatureController::Transfer(TransferRequestView request,
                                        TransferCompleter::Sync& completer) {
  FDF_SLOG(INFO, "Received transfer request");

  if (request->transactions.count() < 1) {
    completer.ReplyError(ZX_ERR_INVALID_ARGS);
    return;
  }

  // Create a vector of read transfers
  fidl::Arena allocator;
  std::vector<fidl::VectorView<uint8_t>> read_data;

  for (size_t i = 0; i < request->transactions.count(); ++i) {
    if (!request->transactions[i].has_data_transfer()) {
      completer.ReplyError(ZX_ERR_INVALID_ARGS);
      return;
    }

    const auto& transfer = request->transactions[i].data_transfer();

    if (transfer.is_write_data()) {
      // Handle write transaction.
      if (transfer.write_data().count() <= 0) {
        completer.ReplyError(ZX_ERR_INVALID_ARGS);
        return;
      }

      HandleWrite(transfer.write_data());
    } else {
      // Handle read transaction.
      if (transfer.read_size() <= 0) {
        completer.ReplyError(ZX_ERR_INVALID_ARGS);
        return;
      }

      // Convert read data from local to big-endian
      auto read_value = htobe16(temperature_);
      auto read_bytes = fidl::VectorView<uint8_t>(allocator, transfer.read_size());
      for (size_t i = 0; i < read_bytes.count(); i++) {
        read_bytes[i] = read_value >> (i * 8) & 0xff;
      }
      read_data.push_back(read_bytes);
    }
  }

  // Complete the transaction, returning any read data
  auto read_results = fidl::VectorView<fidl::VectorView<uint8_t>>(allocator, read_data.size());
  for (size_t i = 0; i < read_data.size(); i++) {
    read_results[i] = read_data[i];
  }

  completer.ReplySuccess(read_results);
}

}  // namespace i2c_temperature

FUCHSIA_DRIVER_RECORD_CPP_V1(i2c_temperature::I2cTemperatureController);
