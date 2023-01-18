// Copyright 2021 The Fuchsia Authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef FUCHSIA_SDK_EXAMPLES_EXAMPLE_DRIVER_EXAMPLE_DRIVER_H_
#define FUCHSIA_SDK_EXAMPLES_EXAMPLE_DRIVER_EXAMPLE_DRIVER_H_

#include <lib/driver/compat/cpp/compat.h>
#include <lib/driver/compat/cpp/context.h>
#include <lib/driver/component/cpp/driver_cpp.h>

namespace example_driver {

class ExampleDriver : public fdf::DriverBase {
 public:
  ExampleDriver(fdf::DriverStartArgs start_args,
                fdf::UnownedSynchronizedDispatcher driver_dispatcher)
      : fdf::DriverBase("example-driver", std::move(start_args), std::move(driver_dispatcher)) {}
  virtual ~ExampleDriver() = default;

  zx::result<> Start() override;

 private:
  void InitializeCompatService(zx::result<std::shared_ptr<compat::Context>> result);

  std::optional<compat::DeviceServer> child_;
  std::shared_ptr<compat::Context> compat_context_;
};

}  // namespace example_driver

#endif  // FUCHSIA_SDK_EXAMPLES_EXAMPLE_DRIVER_EXAMPLE_DRIVER_H_
