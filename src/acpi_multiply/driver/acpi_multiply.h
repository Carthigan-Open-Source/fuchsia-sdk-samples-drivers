// Copyright 2022 The Fuchsia Authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef SRC_ACPI_MULTIPLY_ACPI_MULTIPLY_H_
#define SRC_ACPI_MULTIPLY_ACPI_MULTIPLY_H_

#include <fidl/fuchsia.examples.acpi.multiply/cpp/wire.h>
#include <lib/driver2/driver2_cpp.h>

#include "multiplier.h"

namespace acpi_multiply {

// Sample driver for a virtual "multiplier" device described using ACPI.
class AcpiMultiplyDriver : public driver::DriverBase {
 public:
  AcpiMultiplyDriver(driver::DriverStartArgs start_args, fdf::UnownedDispatcher driver_dispatcher)
      : driver::DriverBase("acpi-multiply", std::move(start_args), std::move(driver_dispatcher)) {}

  virtual ~AcpiMultiplyDriver() = default;

  zx::status<> Start() override;

 private:
  std::shared_ptr<AcpiMultiplier> multiplier_;

  // Used by the self-test.
  fidl::WireClient<fuchsia_examples_acpi_multiply::Device> client_;
};

}  // namespace acpi_multiply

#endif /* SRC_ACPI_MULTIPLY_ACPI_MULTIPLY_H_ */
