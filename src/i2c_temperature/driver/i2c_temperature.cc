// Copyright 2022 The Fuchsia Authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "i2c_temperature.h"

#include <lib/driver2/record_cpp.h>

#include "constants.h"

namespace i2c_temperature {

// static
zx::status<std::unique_ptr<I2cTemperatureDriver>> I2cTemperatureDriver::Start(
    fuchsia_driver_framework::wire::DriverStartArgs &start_args, fdf::UnownedDispatcher dispatcher,
    fidl::WireSharedClient<fuchsia_driver_framework::Node> node, driver::Namespace ns,
    driver::Logger logger) {
  auto driver = std::make_unique<I2cTemperatureDriver>(
      dispatcher->async_dispatcher(), std::move(node), std::move(ns), std::move(logger));
  auto result = driver->Run(std::move(start_args.outgoing_dir()));
  if (result.is_error()) {
    return result.take_error();
  }

  return zx::ok(std::move(driver));
}

zx::status<> I2cTemperatureDriver::Run(fidl::ServerEnd<fuchsia_io::Directory> outgoing_dir) {
  // Connect to the I2C bus controller.
  auto channel_result = SetupI2cChannel();
  if (channel_result.is_error()) {
    return channel_result.take_error();
  }

  // Serve the fuchsia.examples.i2c.temperature/Device protocol to clients through the
  // fuchsia.examples.i2c.temperature/Service wrapper.
  component::ServiceHandler handler;
  fuchsia_examples_i2c_temperature::Service::Handler service(&handler);

  auto device_handler =
      [this](fidl::ServerEnd<fuchsia_examples_i2c_temperature::Device> request) -> void {
    auto server_impl = std::make_unique<I2cTemperatureServer>(ns_, dispatcher_, i2c_channel_);
    fidl::BindServer(dispatcher_, std::move(request), std::move(server_impl),
                     std::mem_fn(&I2cTemperatureServer::OnUnbound));
  };
  auto result = service.add_device(device_handler);
  ZX_ASSERT(result.is_ok());

  result = outgoing_.AddService<fuchsia_examples_i2c_temperature::Service>(std::move(handler));
  if (result.is_error()) {
    FDF_SLOG(ERROR, "Failed to add service", KV("status", result.status_string()));
    return result.take_error();
  }

  auto status = outgoing_.Serve(std::move(outgoing_dir));
  if (status.is_error()) {
    FDF_SLOG(ERROR, "Failed to serve outgoing directory", KV("status", status.status_string()));
    return status.take_error();
  }

  // Reset the sensor.
  auto write_result = i2c_channel_->Write16(kSoftResetCommand);
  if (write_result.is_error()) {
    FDF_SLOG(ERROR, "Failed to send reset command: ", KV("status", write_result.status_string()));
    return write_result.take_error();
  }

  // Read the initial temperature value.
  auto read_result = i2c_channel_->Read16();
  if (read_result.is_error()) {
    FDF_SLOG(ERROR, "Failed to read temperature: ", KV("status", read_result.status_string()));
    return read_result.take_error();
  }

  uint32_t temperature = read_result.value();
  FDF_SLOG(INFO, "I2C temperature: ", KV("temperature", temperature));

  return zx::ok();
}

// Connect to the `fuchsia.hardware.i2c/Device` protocol offered by the parent device node.
zx::status<> I2cTemperatureDriver::SetupI2cChannel() {
  auto client_endpoint = ns_.Connect<fuchsia_hardware_i2c::Device>();
  if (client_endpoint.status_value() != ZX_OK) {
    FDF_SLOG(ERROR, "Failed to setup I2cChannel", KV("status", client_endpoint.status_string()));
    return client_endpoint.take_error();
  }

  auto i2c_client = fidl::WireClient(std::move(*client_endpoint), dispatcher_);
  i2c_channel_ = std::make_shared<I2cChannel>(std::move(i2c_client));
  return zx::ok();
}

// Protocol method in `fuchsia.examples.i2c.temperature` to return the current temperature
void I2cTemperatureServer::ReadTemperature(ReadTemperatureRequestView request,
                                           ReadTemperatureCompleter::Sync &completer) {
  auto channel = i2c_channel_.lock();
  if (!channel) {
    FDF_LOG(ERROR, "Unable to access I2C channel.");
    completer.ReplyError(ZX_ERR_BAD_STATE);
    return;
  }

  // Send a command to start the measurement.
  auto status = channel->Write16(kStartMeasurementCommand);
  if (status.is_error()) {
    FDF_SLOG(ERROR, "Failed to send measurement command: ", KV("status", status.status_string()));
    completer.ReplyError(status.status_value());
    return;
  }

  // Read the temperature measurement.
  auto temp_result = channel->Read16();
  if (temp_result.is_error()) {
    FDF_SLOG(ERROR, "Failed to read temperature: ", KV("status", temp_result.status_string()));
    completer.ReplyError(temp_result.status_value());
    return;
  }

  auto temp_value = static_cast<uint32_t>(temp_result.value());
  FDF_SLOG(INFO, "Received temperature: ", KV("value", temp_value));
  return completer.ReplySuccess(temp_value);
}

// Protocol method in `fuchsia.examples.i2c.temperature` to reset the temperature senseor
void I2cTemperatureServer::ResetSensor(ResetSensorRequestView request,
                                       ResetSensorCompleter::Sync &completer) {
  auto channel = i2c_channel_.lock();
  if (!channel) {
    FDF_LOG(ERROR, "Unable to access I2C channel.");
    completer.ReplyError(ZX_ERR_BAD_STATE);
    return;
  }

  // Send the reset command.
  auto result = channel->Write16(kSoftResetCommand);
  if (result.is_error()) {
    FDF_SLOG(ERROR, "Failed to send reset command: ", KV("status", result.status_string()));
    completer.ReplyError(result.status_value());
    return;
  }
}

}  // namespace i2c_temperature

FUCHSIA_DRIVER_RECORD_CPP_V1(i2c_temperature::I2cTemperatureDriver);
