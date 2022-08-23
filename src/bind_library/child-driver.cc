// Copyright 2022 The Fuchsia Authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "src/bind_library/child-driver.h"

#include <fidl/fuchsia.examples.gizmo/cpp/wire.h>

namespace fdf {
using namespace fuchsia_driver_framework;
}  // namespace fdf

namespace child_driver {

// static
zx::status<std::unique_ptr<ChildDriver>> ChildDriver::Start(fdf::wire::DriverStartArgs& start_args,
                                                            fdf::UnownedDispatcher dispatcher,
                                                            fidl::WireSharedClient<fdf::Node> node,
                                                            driver::Namespace ns,
                                                            driver::Logger logger) {
  auto driver = std::make_unique<ChildDriver>(dispatcher->async_dispatcher(), std::move(node),
                                              std::move(ns), std::move(logger));
  auto result = driver->Run();
  if (result.is_error()) {
    return result.take_error();
  }
  return zx::ok(std::move(driver));
}

// private
zx::status<> ChildDriver::Run() {
  auto open_result = ns_.OpenService<fuchsia_examples_gizmo::Service>("default");
  if (open_result.is_error()) {
    FDF_SLOG(WARNING, "Failed to connect to gizmo service.",
             KV("status", open_result.status_string()));
    return open_result.take_error();
  }
  auto service = std::move(open_result.value());

  auto connect_result = service.connect_testing();
  if (connect_result.is_error()) {
    FDF_SLOG(WARNING, "Failed to connect to TestingProtocol.",
             KV("status", connect_result.status_string()));
    return connect_result.take_error();
  }
  fidl::WireClient<fuchsia_examples_gizmo::TestingProtocol> client =
      fidl::WireClient(std::move(connect_result.value()), dispatcher_);

  auto get_result = client.sync()->Get();
  if (!get_result.ok()) {
    FDF_SLOG(WARNING, "Failed to send Get to TestingProtocol.",
             KV("status", get_result.error().status_string()));
    return zx::error(get_result.error().status());
  }

  FDF_LOG(INFO, "Succeeded!");
  return zx::ok();
}

}  // namespace child_driver

FUCHSIA_DRIVER_RECORD_CPP_V1(child_driver::ChildDriver);
