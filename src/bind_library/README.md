# Bind library code generation driver sample

This project is a sample of the bind library code generation feature. It contaains
two drivers, a parent and child.

The parent driver creates a child node with some properties from the bind library's generated
C++ library to showcase its usage in code.

The child driver will bind to this node by specifying in its bind rules
the node properties the parent driver has specified.

To run this sample you can use the QEMU emulator which can be started by following steps 1-5 from
[start-the-emulator](https://fuchsia.dev/fuchsia-src/get-started/sdk/get-started-with-driver#start-the-emulator).

Then you can use Bazel to run both the parent and child drivers.

Run the parent:

```posix-terminal
bazel run --config=fuchsia_x64 //src/bind_library:parent_pkg.parent_component
```

Confirm that the parent driver was bound to a node.

Run the child:
```posix-terminal
bazel run --config=fuchsia_x64 //src/bind_library:child_pkg.child_component
```

Confirm that the child driver was bound to a node.

You can check the logs of these drivers using:

```posix-terminal
ffx log --tags driver --filter universe-pkg-drivers
```

You should see the following logs:

```none {:.devsite-disable-click-to-copy}
[parent-driver.cc:128] Received TestingProtocol.Get request.
[child-driver.cc:46] Succeeded!
```
