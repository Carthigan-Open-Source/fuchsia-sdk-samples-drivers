// Copyright 2022 The Fuchsia Authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "src/qemu_edu/qemu_edu.h"

namespace fdf = fuchsia_driver_framework;

namespace qemu_edu {

namespace fio = fuchsia_io;

// static
zx::status<std::unique_ptr<QemuEduDriver>> QemuEduDriver::Start(
    fdf::wire::DriverStartArgs& start_args, async_dispatcher_t* dispatcher,
    fidl::WireSharedClient<fdf::Node> node, driver::Namespace ns,
    driver::Logger logger) {
  auto driver = std::make_unique<QemuEduDriver>(
      dispatcher, std::move(node), std::move(ns), std::move(logger));
  auto result = driver->Run(dispatcher, std::move(start_args.outgoing_dir()));
  if (result.is_error()) {
    return result.take_error();
  }
  return zx::ok(std::move(driver));
}

zx::status<> QemuEduDriver::Run(async_dispatcher* dispatcher,
                                fidl::ServerEnd<fio::Directory> outgoing_dir) {
  FDF_SLOG(DEBUG, "Debug world");
  FDF_SLOG(INFO, "Hello world", KV("The answer is", 42));
  outgoing_ = std::move(outgoing_dir);
  return zx::ok();
  ;
}

}  // namespace qemu_edu

FUCHSIA_DRIVER_RECORD_CPP_V1(qemu_edu::QemuEduDriver);
