# haptech
The core functionality of the Haptech project.

## Supported platforms
- macOS (Sort of works, may be broken on core launch)
- Linux (Ubuntu 22.04/24.04)
- Windows via WSL2 (Ubuntu). Native Windows builds are not supported.

## Clone the repository

Clone the project together with its required submodules:

```bash
git clone --recurse-submodules https://github.com/nimaakbari4/haptech.git
cd haptech
```

If you already cloned the repository, initialize its submodules:

```bash
cd haptech
git submodule update --init --recursive
```

## Prerequisites for physical Franka FR3 operation

- A real-time Linux kernel and permission to use real-time scheduling.
  A generic kernel can be used for compilation.
- Robot firmware compatible with the pinned libfranka version, 0.21.3.
- Pinocchio and its dependencies installed before building.
  The build searches `/opt/openrobots` and `/usr`.
  The bootstrap script does not install Pinocchio.
- The correct end-effector profile configured in Franka Desk.

WSL2 instructions are for software development, not physical robot control.

The updated fork still requires a full build and physical robot verification.

## One‑command setup

```bash
make bootstrap
```

What this does:
- Installs system prerequisites (C/C++ toolchain, OpenGL/X11 dev, Protobuf, gRPC, Poco, etc.)
- Initializes git submodules
- Bootstraps vcpkg (manifest mode)
- Creates Python virtualenv and installs `python_client` requirements
- Verifies `protoc` and `grpc_cpp_plugin` (installs plugin or falls back to vcpkg as needed)
- Regenerates protobuf/gRPC C++ stubs if stale
- Builds `core/bin/core`

Flags (pass via `ARGS`):
- `make bootstrap ARGS="--no-build"`  # install/setup only
- `make bootstrap ARGS="--regen"`     # force regenerate protobuf/gRPC stubs (C++ + Python)

## Windows (via WSL2)
Use WSL2 with Ubuntu, then run the same command inside the distro:
```bash
make bootstrap
```

## Manual build
```bash
git submodule update --init --recursive
cd core && make
```

## Running
Server (C++):
(From root directory)
```bash
./scripts/start_core_lab.sh
```

### Python client

Run these commands from the repository root. If you built the server manually in a fresh clone, set up the Python environment and generate the client’s gRPC files before launching the client:

```bash
python3 -m venv .venv
source .venv/bin/activate
python -m pip install -r python_client/requirements.txt
python -m grpc_tools.protoc -I proto \
  --python_out=python_client \
  --grpc_python_out=python_client \
  proto/franka_trial.proto
```

Repeat the generation command if `proto/franka_trial.proto` changes or the generated files are removed. If you see `ModuleNotFoundError: No module named 'franka_trial_pb2_grpc'`, run the generation command in this checkout.

To launch the client:

```bash
source .venv/bin/activate
python python_client/main.py
```

## Regenerate protobuf/gRPC
On demand:
```bash
make bootstrap ARGS="--regen --no-build"
```

## Troubleshooting
- If `protoc-gen-grpc`/`grpc_cpp_plugin` is missing, the bootstrap will install `protobuf-compiler-grpc` or use vcpkg to provide the plugin automatically.
- If the Python client can’t import `grpc`, make sure you’re using the project venv: `source .venv/bin/activate` then `pip install -r python_client/requirements.txt`.
- Eigen binder errors (e.g., `std::binder1st/binder2nd` not found) when compiling with C++17: ensure the system Eigen is used (installed by bootstrap) and avoid picking up any vendored/ancient Eigen from submodules.
- Protobuf header not found (e.g., `generated_message_table_driven.h`): your generated C++ stubs are out of sync with the installed Protobuf version. Regenerate with `make bootstrap ARGS="--regen --no-build"`.
- Submodules out of sync or fetch failures: run `git submodule sync --recursive && git submodule update --init --recursive`.

## Trial haptic constraints

Add a `haptic_constraint` entry inside the experiment XML's top-level
`<Objects>` element. The controller uses it as a force field and creates no
scene geometry for it. For a +Y reach with a target centered 0.25 m from
the start, this example places a wall at `y = 0.27 m`. It pushes toward
negative Y after the handle crosses it.

```xml
<Object id="wall" type="haptic_constraint">
  <Position x="0" y="0.27" z="0"/>
  <Orientation x="0" y="-1" z="0"/>
  <Parameters kind="wall" stiffness_n_m="200"/>
</Object>
```

| `kind` | `Position` | `Orientation` |
| --- | --- | --- |
| `point` | Spring anchor | Use `0, 0, 0` |
| `line` | Any point on the infinite line | Direction of the line |
| `plane` | Any point on the infinite plane | Plane normal. Both sides pull toward the plane. |
| `wall` | Any point on the infinite wall | Normal pointing into the free side. The spring acts only across the wall. |

Use physical metres relative to the task start, with axes aligned to the
device frame. For Nima reaching the origin is the same GREEN position used
to place the target. Other trials capture the handle position on the first
active haptic cycle after the start condition. The origin stays fixed for
the trial. Orientation components are a vector.
The server normalizes directions and normals. Stiffness defaults to
`200 N/m` and applies after the force ramps in. Entries are opt-in per trial.
Multiple entries contribute to the same force request.

In Nima reaching trials, the constraints engage during the movement phases
and yield to the automatic return. With force recording enabled, the
`force_x`, `force_y`, and `force_z` columns include the configured constraint
contribution in the HapTech force request before device processing. Dedicated
cup-and-ball force fields continue to describe the pendulum contribution.
