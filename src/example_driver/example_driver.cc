// Copyright 2021 The Fuchsia Authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "example_driver.h"

#include <fidl/fuchsia.driver.compat/cpp/wire.h>

#include "greeter.h"

namespace example_driver {

namespace {

zx::status<fidl::ClientEnd<fuchsia_driver_compat::Device>> ConnectToParentDevice(
    const driver::Namespace* ns, std::string_view name) {
  auto result = ns->OpenService<fuchsia_driver_compat::Service>(name);
  if (result.is_error()) {
    return result.take_error();
  }
  return result.value().connect_device();
}

}  // namespace

// static
zx::status<std::unique_ptr<ExampleDriver>> ExampleDriver::Start(
    fuchsia_driver_framework::wire::DriverStartArgs& start_args, fdf::UnownedDispatcher dispatcher,
    fidl::WireSharedClient<fuchsia_driver_framework::Node> node, driver::Namespace ns, driver::Logger logger) {
  auto driver = std::make_unique<ExampleDriver>(dispatcher->async_dispatcher(), std::move(node),
                                                std::move(ns), std::move(logger));
  auto result = driver->Run(dispatcher->async_dispatcher(), std::move(start_args.outgoing_dir()));
  if (result.is_error()) {
    return result.take_error();
  }
  return zx::ok(std::move(driver));
}

zx::status<> ExampleDriver::Run(async_dispatcher* dispatcher,
                                fidl::ServerEnd<fuchsia_io::Directory> outgoing_dir) {
  // Connect to the parent device node.
  auto parent = ConnectToParentDevice(&ns_, "default");
  if (parent.status_value() != ZX_OK) {
    FDF_SLOG(ERROR, "Failed to connect to parent", KV("status", parent.status_string()));
    return parent.take_error();
  }

  FDF_SLOG(INFO, example_driver::greeting(Name()).c_str());
  return zx::ok();
}

}  // namespace example_driver

FUCHSIA_DRIVER_RECORD_CPP_V1(example_driver::ExampleDriver);
