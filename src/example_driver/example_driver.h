// Copyright 2021 The Fuchsia Authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef FUCHSIA_SDK_EXAMPLES_CC_EXAMPLE_DRIVER_H_
#define FUCHSIA_SDK_EXAMPLES_CC_EXAMPLE_DRIVER_H_

#include <lib/driver2/driver2_cpp.h>

namespace example_driver {

class ExampleDriver : public driver::DriverBase {
  static constexpr std::string_view NAME = "example-driver";

 public:
  ExampleDriver(driver::DriverStartArgs start_args, fdf::UnownedDispatcher driver_dispatcher)
      : driver::DriverBase(NAME, std::move(start_args), std::move(driver_dispatcher)) {}
  virtual ~ExampleDriver() = default;

  zx::status<> Start() override;
};

}  // namespace example_driver

#endif
