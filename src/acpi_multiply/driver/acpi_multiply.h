// Copyright 2022 The Fuchsia Authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef SRC_ACPI_MULTIPLY_ACPI_MULTIPLY_H_
#define SRC_ACPI_MULTIPLY_ACPI_MULTIPLY_H_

#include <fidl/fuchsia.driver.framework/cpp/wire.h>
#include <fidl/fuchsia.examples.acpi.multiply/cpp/wire.h>
#include <fidl/fuchsia.hardware.acpi/cpp/wire.h>
#include <lib/driver2/logger.h>
#include <lib/driver2/namespace.h>
#include <lib/fdf/cpp/dispatcher.h>
#include <lib/sys/component/llcpp/outgoing_directory.h>

#include "multiplier.h"

namespace acpi_multiply {

// FIDL server implementation for the `fuchsia.examples.acpi.multiply/Device` protocol
class AcpiMultiplyServer : public fidl::WireServer<fuchsia_examples_acpi_multiply::Device> {
 public:
  explicit AcpiMultiplyServer(driver::Namespace& ns, async_dispatcher_t* dispatcher,
                              std::weak_ptr<AcpiMultiplier> multiplier)
      : multiplier_(multiplier) {
    auto logger_result = driver::Logger::Create(ns, dispatcher, "acpi-multiply-server");
    ZX_ASSERT(logger_result.is_ok());
    logger_ = std::move(*logger_result);
  }

  void Multiply(MultiplyRequestView request, MultiplyCompleter::Sync& completer) override;

  // This method is called when a server connection is torn down.
  void OnUnbound(fidl::UnbindInfo info,
                 fidl::ServerEnd<fuchsia_examples_acpi_multiply::Device> server_end) {
    if (!info.is_user_initiated()) {
      FDF_LOG(ERROR, "Client connection unbound: %s", info.status_string());
    }
  }

 private:
  driver::Logger logger_;
  std::weak_ptr<AcpiMultiplier> multiplier_;
};

// Sample driver for a virtual "multiplier" device described using ACPI.
class AcpiMultiplyDriver {
 public:
  AcpiMultiplyDriver(async_dispatcher_t* dispatcher,
                     fidl::WireSharedClient<fuchsia_driver_framework::Node> node,
                     driver::Namespace ns, driver::Logger logger)
      : dispatcher_(dispatcher),
        node_(std::move(node)),
        outgoing_(component::OutgoingDirectory::Create(dispatcher)),
        ns_(std::move(ns)),
        logger_(std::move(logger)) {}

  virtual ~AcpiMultiplyDriver() = default;

  static constexpr const char* Name() { return "acpi-multiply"; }

  static zx::status<std::unique_ptr<AcpiMultiplyDriver>> Start(
      fuchsia_driver_framework::wire::DriverStartArgs& start_args,
      fdf::UnownedDispatcher dispatcher,
      fidl::WireSharedClient<fuchsia_driver_framework::Node> node, driver::Namespace ns,
      driver::Logger logger);

 private:
  zx::status<> Run(fidl::ServerEnd<fuchsia_io::Directory> outgoing_dir);

  async_dispatcher_t* const dispatcher_;

  fidl::WireSharedClient<fuchsia_driver_framework::Node> node_;

  component::OutgoingDirectory outgoing_;
  driver::Namespace ns_;
  driver::Logger logger_;

  std::shared_ptr<AcpiMultiplier> multiplier_;

  // Used by the self-test.
  fidl::WireClient<fuchsia_examples_acpi_multiply::Device> client_;
};

}  // namespace acpi_multiply

#endif /* SRC_ACPI_MULTIPLY_ACPI_MULTIPLY_H_ */
