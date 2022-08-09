// Copyright 2022 The Fuchsia Authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

// [START imports]
#include "qemu_edu.h"
// [END imports]

// [START compat_imports]
#include "driver_compat.h"
// [END compat_imports]

// [START hw_imports]
#include "registers.h"
// [END hw_imports]

// [START namespace_start]
namespace qemu_edu {
// [END namespace_start]

// [START driver_start]
// Static start hook called by the driver framwork on bind
zx::status<std::unique_ptr<QemuEduDriver>> QemuEduDriver::Start(
    fuchsia_driver_framework::wire::DriverStartArgs& start_args, fdf::UnownedDispatcher dispatcher,
    fidl::WireSharedClient<fuchsia_driver_framework::Node> node, driver::Namespace ns,
    driver::Logger logger) {
  // Create a unique driver instance
  auto driver = std::make_unique<QemuEduDriver>(dispatcher->async_dispatcher(), std::move(node),
                                                std::move(ns), std::move(logger));
  // Initialize the driver instance
  auto result = driver->Run(dispatcher->async_dispatcher(), std::move(start_args.outgoing_dir()));
  if (result.is_error()) {
    return result.take_error();
  }

  return zx::ok(std::move(driver));
}
// [END driver_start]

// [START run_method_start]
// Initialize this driver instance
zx::status<> QemuEduDriver::Run(async_dispatcher* dispatcher,
                                fidl::ServerEnd<fuchsia_io::Directory> outgoing_dir) {
// [END run_method_start]
  // [START connect_device]
  // Connect to the parent device node.
  auto parent = edu_driver_compat::ConnectToParentDevice(&ns_, "default");
  if (parent.is_error()) {
    FDF_SLOG(ERROR, "Failed to connect to parent", KV("status", parent.status_string()));
    return parent.take_error();
  }

  // Connect to fuchsia.hardware.pci FIDL protocol from the parent device
  auto pci_endpoints = fidl::CreateEndpoints<fuchsia_hardware_pci::Device>();
  if (pci_endpoints.is_error()) {
    return pci_endpoints.take_error();
  }
  auto connect_result = fidl::WireCall(*parent)->ConnectFidl(
      fidl::StringView::FromExternal(fidl::DiscoverableProtocolName<fuchsia_hardware_pci::Device>),
      pci_endpoints->server.TakeChannel());
  if (!connect_result.ok()) {
    return zx::error(connect_result.status());
  }
  // [END connect_device]

  // [START hw_resources]
  // Map hardware resources from the PCI device
  auto pci_status = MapInterruptAndMmio(std::move(pci_endpoints->client));
  if (pci_status.is_error()) {
    return pci_status.take_error();
  }
  // [END hw_resources]

  // [START device_registers]
  // Report the version information from the edu device.
  auto version_reg = edu_device_registers::Identification::Get().ReadFrom(&*mmio_);
  FDF_SLOG(INFO, "edu device version", KV("major", version_reg.major_version()),
           KV("minor", version_reg.minor_version()));
  // [END device_registers]

  // [START devfs_export]
  // Add the fuchsia.hardware.qemuedu/Device protocol to be served as
  // "/svc/fuchsia.hardware.qemuedu/default/device"
  component::ServiceHandler handler;
  fuchsia_hardware_qemuedu::Service::Handler service(&handler);

  auto device_handler =
      [this, dispatcher](fidl::ServerEnd<fuchsia_hardware_qemuedu::Device> server_end) -> void {
    fidl::BindServer<fidl::WireServer<fuchsia_hardware_qemuedu::Device>>(
        dispatcher, std::move(server_end), this);
  };
  auto result = service.add_device(device_handler);
  ZX_ASSERT(result.is_ok());

  result = outgoing_.AddService<fuchsia_hardware_qemuedu::Service>(std::move(handler));
  if (result.is_error()) {
    FDF_SLOG(ERROR, "Failed to add Device service", KV("status", result.status_string()));
    return result.take_error();
  }

  const std::string kExportName = std::string("svc/") + fuchsia_hardware_qemuedu::Service::Name +
                                  "/" + component::kDefaultInstance + "/device";
  auto service_dir = fidl::StringView::FromExternal(kExportName);

  // Construct a devfs path that matches the device nodes topological path
  auto path_result = fidl::WireCall(*parent)->GetTopologicalPath();
  if (!path_result.ok()) {
    FDF_SLOG(ERROR, "Failed to get topological path", KV("status", path_result.status_string()));
    return zx::error(path_result.status());
  }
  std::string parent_path(path_result->path.get());
  auto devfs_path = fidl::StringView::FromExternal(parent_path.append("/").append(Name()));

  // Export an entry to devfs for fuchsia.hardware.qemuedu as a generic device
  auto devfs_dir = edu_driver_compat::ExportDevfsEntry(&ns_, service_dir, devfs_path, 0);
  if (devfs_dir.is_error()) {
    FDF_SLOG(ERROR, "Failed to export service", KV("status", devfs_dir.status_string()));
    return devfs_dir.take_error();
  }
  // [END devfs_export]

  // [START serve_outgoing]
  // Serve the driver's FIDL protocol to clients
  auto status = outgoing_.Serve(std::move(devfs_dir.value()));
  if (status.is_error()) {
    FDF_SLOG(ERROR, "Failed to serve devfs directory", KV("status", status.status_string()));
    return status.take_error();
  }
  status = outgoing_.Serve(std::move(outgoing_dir));
  if (status.is_error()) {
    FDF_SLOG(ERROR, "Failed to serve outgoing directory", KV("status", status.status_string()));
    return status.take_error();
  }
  // [END serve_outgoing]

// [START run_method_end]
  return zx::ok();
}
// [END run_method_end]

// [START interrupt_mmio]
// Initialize PCI device hardware resources
zx::status<> QemuEduDriver::MapInterruptAndMmio(
    fidl::ClientEnd<fuchsia_hardware_pci::Device> pci_client) {
  auto pci = fidl::BindSyncClient(std::move(pci_client));

  // Retrieve the Base Address Register (BAR) for PCI Region 0
  auto bar = pci->GetBar(0);
  if (!bar.ok()) {
    FDF_SLOG(ERROR, "failed to get bar", KV("status", bar.status()));
    return zx::error(bar.status());
  }
  if (bar->is_error()) {
    FDF_SLOG(ERROR, "failed to get bar", KV("status", bar->error_value()));
    return zx::error(bar->error_value());
  }

  // Create a Memory-Mapped I/O (MMIO) region over BAR0
  {
    auto& bar_result = bar->value()->result;
    if (!bar_result.result.is_vmo()) {
      FDF_SLOG(ERROR, "unexpected bar type");
      return zx::error(ZX_ERR_NO_RESOURCES);
    }
    zx::status<fdf::MmioBuffer> mmio = fdf::MmioBuffer::Create(
        0, bar_result.size, std::move(bar_result.result.vmo()), ZX_CACHE_POLICY_UNCACHED_DEVICE);
    if (mmio.is_error()) {
      FDF_SLOG(ERROR, "failed to map mmio", KV("status", mmio.status_value()));
      return mmio.take_error();
    }
    mmio_ = *std::move(mmio);
  }

  // Configure interrupt handling for the device
  auto result = pci->SetInterruptMode(fuchsia_hardware_pci::wire::InterruptMode::kLegacy, 1);
  if (!result.ok()) {
    FDF_SLOG(ERROR, "failed configure interrupt mode", KV("status", result.status()));
    return zx::error(result.status());
  }
  if (result->is_error()) {
    FDF_SLOG(ERROR, "failed configure interrupt mode", KV("status", result->error_value()));
    return zx::error(result->error_value());
  }

  // Map the device's interrupt to a system IRQ
  auto interrupt = pci->MapInterrupt(0);
  if (!interrupt.ok()) {
    FDF_SLOG(ERROR, "failed to map interrupt", KV("status", interrupt.status()));
    return zx::error(interrupt.status());
  }
  if (interrupt->is_error()) {
    FDF_SLOG(ERROR, "failed to map interrupt", KV("status", interrupt->error_value()));
    return zx::error(interrupt->error_value());
  }
  irq_ = std::move(interrupt->value()->interrupt);

  return zx::ok();
}
// [END interrupt_mmio]

// [START compute_factorial]
// Driver Service: Compute factorial on the edu device
void QemuEduDriver::ComputeFactorial(ComputeFactorialRequestView request,
                                     ComputeFactorialCompleter::Sync& completer) {
  // Write a value into the factorial register.
  uint32_t input = request->input;

  mmio_->Write32(input, edu_device_registers::kFactorialCompoutationOffset);

  // Busy wait on the factorial status bit.
  while (true) {
    const auto status = edu_device_registers::Status::Get().ReadFrom(&*mmio_);
    if (!status.busy())
      break;
  }

  // Return the result.
  uint32_t factorial = mmio_->Read32(edu_device_registers::kFactorialCompoutationOffset);

  FDF_SLOG(INFO, "Replying with", KV("factorial", factorial));
  completer.Reply(factorial);
}
// [END compute_factorial]

// [START liveness_check]
// Driver Service: Complete a liveness check on the edu device
void QemuEduDriver::LivenessCheck(LivenessCheckRequestView request,
                                  LivenessCheckCompleter::Sync& completer) {
  constexpr uint32_t kChallenge = 0xdeadbeef;
  constexpr uint32_t kExpectedResponse = ~(kChallenge);

  // Write the challenge and observe that the expected response is received.
  mmio_->Write32(kChallenge, edu_device_registers::kLivenessCheckOffset);
  auto value = mmio_->Read32(edu_device_registers::kLivenessCheckOffset);

  const bool alive = value == kExpectedResponse;

  FDF_SLOG(INFO, "Replying with", KV("result", alive));
  completer.Reply(alive);
}
// [END liveness_check]

// [START namespace_end]
}  // namespace qemu_edu
// [END namespace_end]

// [START driver_hook]
// Register driver hooks with the framework
FUCHSIA_DRIVER_RECORD_CPP_V1(qemu_edu::QemuEduDriver);
// [END driver_hook]
