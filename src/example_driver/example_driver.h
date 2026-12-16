// Copyright 2021 The Fuchsia Authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef FUCHSIA_SDK_EXAMPLES_EXAMPLE_DRIVER_EXAMPLE_DRIVER_H_
#define FUCHSIA_SDK_EXAMPLES_EXAMPLE_DRIVER_EXAMPLE_DRIVER_H_

#include <lib/driver/component/cpp/driver_base2.h>

namespace example_driver {

class ExampleDriver : public fdf::DriverBase2 {
 public:
  ExampleDriver() : fdf::DriverBase2("example-driver") {}
  virtual ~ExampleDriver() = default;

  zx::result<> Start(fdf::DriverContext context) override;

 private:
};

}  // namespace example_driver

#endif  // FUCHSIA_SDK_EXAMPLES_EXAMPLE_DRIVER_EXAMPLE_DRIVER_H_
