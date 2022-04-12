# Fuchsia samples using the Fuchsia SDK

This repository contains instructions and source code to build, package and run
Fuchsia samples using only the Fuchsia SDK. To update the dependencies of this
repository, follow the instructions in
[update_dependencies.md](update_dependencies.md).

## Requirements

1. Install Bazel version 4.x or later by following the instructions at https://bazel.build/install.
   In some Linux distributions, `sudo apt-get install bazel` should be enough.

2. Make sure this repository has the required submodules:

   ```
   git submodule update --recursive --init
   ```

3. Ensure that there are Fuchsia SSH keys in your host machine. You will need
   them for running the Fuchsia emulator.

   ```
    [[ -f "${HOME}/.ssh/fuchsia_ed25519" ]] || ssh-keygen -P "" -t ed25519 -f "${HOME}/.ssh/fuchsia_ed25519" -C "${USER}@$(hostname -f) Shared SSH Key for Fuchsia"

    [[ -f "${HOME}/.ssh/fuchsia_authorized_keys" ]] || ssh-keygen -y -f "${HOME}/.ssh/fuchsia_ed25519" > "${HOME}/.ssh/fuchsia_authorized_keys"
   ```

## Build, run and test the samples

Now the repository is ready to build the samples.

1. Build the samples:

   ```
   bazel build --config=fuchsia_x64 src:samples_repository
   ```

   This command will build all the samples and make them available as packages on a local Fuchsia repository.

2. Fetch an emulator image and start an emulator

   ```
   tools/ffx product-bundle get workstation.qemu-x64
   ```

   Note: drivers can only be loaded on demand if a specific kernel command line
   argument is used. Ideally, the development images should have this set, but
   until they do, please issue the following command to add the missing argument
   to the emulator invocation line:

   ```
   f=~/.local/share/Fuchsia/ffx/pbms/$(tools/ffx sdk version)/workstation.qemu-x64/images/obj/build/images/emulator_flags.json.template \
     grep -q "devmgr.enable-ephemeral=true" $f || \
     sed -i'' '/^\s*"kernel_args": \[/a "devmgr.enable-ephemeral=true",' $f
   ```

   Now you can start the emualator:

   ```
   tools/ffx emu start --net tap -H workstation.qemu-x64
   ```

   Note: product-bundle currently does not download the ephemeral packages,
   including the test_manager package that is needed to run tests.
   Also, if you see any errors related to gsutil, you may need to [authenticate](https://cloud.google.com/storage/docs/authentication) first.
   Temporarily, you need to perform the extra instructions below:

   ```
   mkdir -p product_bundle_pkgs && \
     curl https://storage.googleapis.com/fuchsia/development/$(tools/ffx sdk version)/packages/workstation.qemu-x64-release.tar.gz | \
     tar xzf - -C product_bundle_pkgs && \
     tools/ffx repository add-from-pm -r fuchsia.com product_bundle_pkgs/amber-files && \
     tools/ffx target repository register -r fuchsia.com
   ```


3. Register the samples package repository

   ```
   tools/ffx repository add-from-pm -r fuchsiasamples.com bazel-bin/src/fuchsiasamples.com.repo
   tools/ffx target repository register -r fuchsiasamples.com
   ```

4. (optional) watch the device log in a separate window

   ```
   tools/ffx log
   ```

5. Load the sample drivers

  Now you are ready to register a driver. Starting with the [example driver](src/example_driver):

  First, let's confirm that the driver is not loaded:

  ```
  tools/ffx driver list | grep example_driver
  ```

  The command above should not return any driver named "example_driver" because
  it has not been registered.

  Now register the driver:

  ```
  tools/ffx driver register fuchsia-pkg://fuchsiasamples.com/example_driver#lib/libexample_driver.so
  ```

  The driver now should show in the list of loaded drivers:
  ```
  tools/ffx driver list | grep example_driver
  example_driver      : lib/libexample_driver.so
  ```

  You can also watch in the log that the driver loads correctly. The ffx log
  window should show a message similar to:

  ```
  [88.961][bootstrap/driver_manager][driver_manager.cm][I] Loaded driver 'fuchsia-pkg://fuchsiasamples.com/example_driver#lib/libexample_driver.so'
  ```

