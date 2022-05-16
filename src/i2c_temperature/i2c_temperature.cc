// Copyright 2022 The Fuchsia Authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "src/i2c_temperature/i2c_temperature.h"

#include <lib/driver2/record_cpp.h>

#include "src/i2c_temperature/constants.h"

namespace fio = fuchsia_io;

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

zx::status<> I2cTemperatureDriver::Run(fidl::ServerEnd<fio::Directory> outgoing_dir) {
  auto status = outgoing_.AddProtocol<sample_i2ctemperature::Device>(this, Name());
  if (status.status_value() != ZX_OK) {
    FDF_SLOG(ERROR, "Failed to add protocol", KV("status", status.status_string()));
    return status;
  }

  status = SetupI2cChannel();
  if (status.is_error()) {
    return status.take_error();
  }

  // Reset the sensor.
  auto result = i2c_channel_->Write16(kSoftResetCommand);
  if (result.is_error()) {
    FDF_SLOG(ERROR, "Failed to send reset command: ", KV("status", result.status_string()));
  }

  return zx::ok();
}

zx::status<> I2cTemperatureDriver::SetupI2cChannel() {
  if (i2c_channel_) {
    return zx::ok();
  }

  auto client_endpoint = ns_.Connect<fuchsia_hardware_i2c::Device>();
  if (client_endpoint.status_value() != ZX_OK) {
    FDF_SLOG(ERROR, "Failed to setup I2cChannel", KV("status", client_endpoint.status_string()));
    return client_endpoint.take_error();
  }

  auto i2c_client = fidl::WireClient(std::move(*client_endpoint), dispatcher_);
  i2c_channel_ = std::make_unique<I2cChannel>(std::move(i2c_client));
  return zx::ok();
}

void I2cTemperatureDriver::ReadTemperature(ReadTemperatureRequestView request,
                                           ReadTemperatureCompleter::Sync &completer) {
  auto channel_status = SetupI2cChannel();
  if (channel_status.is_error()) {
    completer.ReplyError(channel_status.status_value());
    return;
  }

  // Send a command to start the measurement.
  auto status = i2c_channel_->Write16(kStartMeasurementCommand);
  if (status.is_error()) {
    FDF_SLOG(ERROR, "Failed to send measurement command: ", KV("status", status.status_string()));
    completer.ReplyError(status.status_value());
    return;
  }

  // Read the temperature measurement.
  auto temp_result = i2c_channel_->Read16();
  if (temp_result.is_error()) {
    FDF_SLOG(ERROR, "Failed to read temperature: ", KV("status", temp_result.status_string()));
    completer.ReplyError(temp_result.status_value());
    return;
  }

  auto temp_value = static_cast<uint32_t>(temp_result.value());
  FDF_SLOG(INFO, "Received temperature: ", KV("value", temp_value));
  return completer.ReplySuccess(temp_value);
}

void I2cTemperatureDriver::ResetSensor(ResetSensorRequestView request,
                                       ResetSensorCompleter::Sync &completer) {
  auto channel_status = SetupI2cChannel();
  if (channel_status.is_error()) {
    completer.ReplyError(channel_status.status_value());
    return;
  }

  auto result = i2c_channel_->Write16(kSoftResetCommand);
  if (result.is_error()) {
    FDF_SLOG(ERROR, "Failed to send reset command: ", KV("status", result.status_string()));
    completer.ReplyError(result.status_value());
    return;
  }
}

}  // namespace i2c_temperature

FUCHSIA_DRIVER_RECORD_CPP_V1(i2c_temperature::I2cTemperatureDriver);
