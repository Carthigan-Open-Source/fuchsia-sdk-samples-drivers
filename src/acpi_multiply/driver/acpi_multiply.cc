// Copyright 2022 The Fuchsia Authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "acpi_multiply.h"

#include <lib/async/cpp/task.h>

namespace {

// FIDL server implementation for the `fuchsia.examples.acpi.multiply/Device` protocol
class AcpiMultiplyServer : public fidl::WireServer<fuchsia_examples_acpi_multiply::Device> {
 public:
  explicit AcpiMultiplyServer(driver::Namespace& ns, async_dispatcher_t* dispatcher,
                              std::weak_ptr<acpi_multiply::AcpiMultiplier> multiplier)
      : multiplier_(multiplier) {
    auto logger_result = driver::Logger::Create(ns, dispatcher, "acpi-multiply-server");
    ZX_ASSERT(logger_result.is_ok());
    logger_ = std::move(*logger_result);
  }

  // Handle incoming connection requests from FIDL clients
  static fidl::ServerBindingRef<fuchsia_examples_acpi_multiply::Device> BindDeviceClient(
      driver::Namespace& ns, async_dispatcher_t* dispatcher,
      std::weak_ptr<acpi_multiply::AcpiMultiplier> multiplier,
      fidl::ServerEnd<fuchsia_examples_acpi_multiply::Device> request) {
    // Bind each connection request to a unique FIDL server instance
    auto server_impl = std::make_unique<AcpiMultiplyServer>(ns, dispatcher, multiplier);
    return fidl::BindServer(dispatcher, std::move(request), std::move(server_impl),
                            std::mem_fn(&AcpiMultiplyServer::OnUnbound));
  }

  // This method is called when a server connection is torn down.
  void OnUnbound(fidl::UnbindInfo info,
                 fidl::ServerEnd<fuchsia_examples_acpi_multiply::Device> server_end) {
    if (info.is_peer_closed()) {
      FDF_LOG(DEBUG, "Client disconnected");
    } else if (!info.is_user_initiated()) {
      FDF_LOG(ERROR, "Client connection unbound: %s", info.status_string());
    }
  }

  void Multiply(MultiplyRequestView request, MultiplyCompleter::Sync& completer) override;

 private:
  driver::Logger logger_;
  std::weak_ptr<acpi_multiply::AcpiMultiplier> multiplier_;
};

// Protocol method in `fuchsia.examples.acpi.multiply` to execute a multiply operation
void AcpiMultiplyServer::Multiply(MultiplyRequestView request, MultiplyCompleter::Sync& completer) {
  auto multiplier = multiplier_.lock();
  if (!multiplier) {
    FDF_LOG(ERROR, "Unable to access ACPI resources.");
    completer.ReplyError(ZX_ERR_BAD_STATE);
    return;
  }

  multiplier->QueueMultiplyOperation(acpi_multiply::AcpiMultiplier::Operation{
      .a = request->a,
      .b = request->b,
      .callback =
          [completer = completer.ToAsync()](
              zx::status<acpi_multiply::AcpiMultiplier::MultiplyResult> status) mutable {
            if (status.is_error()) {
              completer.ReplyError(status.error_value());
              return;
            }

            acpi_multiply::AcpiMultiplier::MultiplyResult result = status.value();
            completer.ReplySuccess(result.value, result.overflow);
          },
  });
}

}  // namespace

namespace acpi_multiply {

zx::status<std::unique_ptr<AcpiMultiplyDriver>> AcpiMultiplyDriver::Start(
    fuchsia_driver_framework::wire::DriverStartArgs& start_args, fdf::UnownedDispatcher dispatcher,
    fidl::WireSharedClient<fuchsia_driver_framework::Node> node, driver::Namespace ns,
    driver::Logger logger) {
  auto driver = std::make_unique<AcpiMultiplyDriver>(
      dispatcher->async_dispatcher(), std::move(node), std::move(ns), std::move(logger));
  auto result = driver->Run(std::move(start_args.outgoing_dir()));
  if (result.is_error()) {
    return result.take_error();
  }

  return zx::ok(std::move(driver));
}

zx::status<> AcpiMultiplyDriver::Run(fidl::ServerEnd<fuchsia_io::Directory> outgoing_dir) {
  // Connect to the ACPI protocol exposed by the parent driver.
  auto client_endpoint = ns_.Connect<fuchsia_hardware_acpi::Device>();
  if (client_endpoint.is_error()) {
    FDF_SLOG(ERROR, "Failed to connect to ACPI", KV("status", client_endpoint.status_string()));
    return client_endpoint.take_error();
  }
  auto acpi_client = fidl::WireSyncClient(std::move(*client_endpoint));

  // Initialize ACPI hardware resources
  multiplier_ = std::make_shared<AcpiMultiplier>(ns_, dispatcher_, std::move(acpi_client));
  auto init_result = multiplier_->SetupMmioAndInterrupts();
  if (init_result.is_error()) {
    FDF_SLOG(ERROR, "Failed to initialize ACPI resources.",
             KV("status", init_result.status_string()));
    return init_result.take_error();
  }

  // Serve the fuchsia.examples.acpi.multiply/Device protocol to clients through the
  // fuchsia.examples.acpi.multiply/Service wrapper.
  component::ServiceHandler handler;
  fuchsia_examples_acpi_multiply::Service::Handler service(&handler);

  auto result = service.add_device(
      [this](fidl::ServerEnd<fuchsia_examples_acpi_multiply::Device> request) -> void {
        AcpiMultiplyServer::BindDeviceClient(ns_, dispatcher_, multiplier_, std::move(request));
      });
  ZX_ASSERT(result.is_ok());

  result = outgoing_.AddService<fuchsia_examples_acpi_multiply::Service>(std::move(handler));
  if (result.is_error()) {
    FDF_SLOG(ERROR, "Failed to add service", KV("status", result.status_string()));
    return result.take_error();
  }

  auto status = outgoing_.Serve(std::move(outgoing_dir));
  if (status.is_error()) {
    FDF_SLOG(ERROR, "Failed to serve outgoing directory", KV("status", status.status_string()));
    return status.take_error();
  }

  // This is not strictly necessary, but it does a multiplication to prove that the driver
  // behaves as expected.
  async::PostTask(dispatcher_, [this]() {
    auto endpoints = fidl::CreateEndpoints<fuchsia_examples_acpi_multiply::Device>();
    if (endpoints.is_error()) {
      FDF_LOG(ERROR, "Failed to create endpoints");
      return;
    }

    auto server_impl = std::make_unique<AcpiMultiplyServer>(ns_, dispatcher_, multiplier_);
    fidl::BindServer(dispatcher_, std::move(endpoints->server), std::move(server_impl),
                     std::mem_fn(&AcpiMultiplyServer::OnUnbound));
    client_.Bind(std::move(endpoints->client), dispatcher_);
    // Do the multiply
    client_->Multiply(UINT32_MAX, 9)
        .Then([this](fidl::WireUnownedResult<fuchsia_examples_acpi_multiply::Device::Multiply>&
                         response) {
          if (response.ok() && response->is_ok()) {
            FDF_SLOG(INFO, "UINT32_MAX*9: Got result",
                     KV("result", response.value().value()->result),
                     KV("overflowed", response.value().value()->overflowed));
          } else {
            FDF_SLOG(ERROR, "Multiply failed",
                     KV("fidl status", (const char*)response.FormatDescription().data()),
                     KV("device status",
                        (const char*)(response.ok() ? response.status_string() : "N/A")));
          }
        });
    client_->Multiply(2, 9).Then(
        [this](
            fidl::WireUnownedResult<fuchsia_examples_acpi_multiply::Device::Multiply>& response) {
          if (response.ok() && response->is_ok()) {
            FDF_SLOG(INFO, "2*9: Got result", KV("result", response.value().value()->result),
                     KV("overflowed", response.value().value()->overflowed));
          } else {
            FDF_SLOG(ERROR, "Multiply failed",
                     KV("fidl status", (const char*)response.FormatDescription().data()),
                     KV("device status",
                        (const char*)(response.ok() ? response.status_string() : "N/A")));
          }
        });
  });
  return zx::ok();
}

}  // namespace acpi_multiply

FUCHSIA_DRIVER_RECORD_CPP_V1(acpi_multiply::AcpiMultiplyDriver);
