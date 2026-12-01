# Privileged Persona tests

The tests of `s_persona` run code and servers under a dedicated server account holding `CAP_SETUID` and
`CAP_SETGID`, with two test accounts. They check the environment itself (the accounts, the capabilities granted in
both ways, working directories that enforce file modes, servers launched by the harness), and, as the feature is
built, that the server runs the commands of a task as its Persona. As this needs root and several accounts, the tests
only run in the image defined here:

- elsewhere, `s_persona` reports itself skipped (exit status 77, recorded by CTest as skipped);
- in the image, recognised by its marker variable or its marker file, it is never skipped, and a missing
  prerequisite (account, tool) makes it fail.

The tests are labelled `privileged`, not `nightly`, and do not run on CI.

## Contents of the image

The image extends an ecFlow build image (by default `marcosbento/lumen:ubuntu-26.04`, set with the build argument
`BASE_IMAGE`) with:

| Item | Value |
|---|---|
| Server account | `ecflow`, running the code under test and the servers |
| Test accounts | `alice`, `bob`, named by the Personas of the tests; `alice` also belongs to the group `personas` |
| Default Persona | `ecflow-default`, without login (`/usr/sbin/nologin`), with a group of its own |
| Account refused as default | `ecflow-sharing`, member of the group `ecflow` of the server account |
| Tools | `setcap`, `getcap` (and `setpriv`, not used by the tests) |
| Markers | `ECF_TEST_PERSONA_IMAGE=1`, and the file `/etc/ecflow-persona-test-image` |

The tests run as root, and use two harnesses:

- in-process: a function runs in a child of the test process, which takes the identity of the server account and
  keeps `CAP_SETUID` and `CAP_SETGID` only, as the server does; it reports its observations through files;
- server-level: a server is launched under the server account, with the two capabilities as ambient capabilities, or
  from a private copy of its executable with file capabilities, and with a configuration file.

Both take the identity of an account themselves (groups, group ids, user ids, then the execution), rather than through
`setpriv`, which executes a program while still holding the capabilities of root: the permission to execute a file
would then not be checked against the account.

Every working directory is created under `/var/tmp`, on the file system of the container, never on the mounted
sources, whose file system may not enforce the modes of files.

## Building and running

Run the commands below from the root of a workspace holding the ecFlow sources and ecbuild, configured with one of
the `linux.base.*` presets; the containers mount the workspace at `/workspace`:

1. Build the image:

   ```bash
   docker build -t ecflow-persona-test ecflow/libs/test/persona/docker
   ```

2. Configure and build in the image:

   ```bash
   docker run --rm -v "$(pwd):/workspace" -w /workspace ecflow-persona-test bash -c \
     "cmake --preset linux.base.gcc_x86-64.all.relwithdebinfo -S . && \
      cmake --build --preset linux.base.gcc_x86-64.all.relwithdebinfo -j 4 --target s_persona ecflow_server ecflow_client"
   ```

3. Run the privileged tests:

   ```bash
   docker run --rm -v "$(pwd):/workspace" -w /workspace ecflow-persona-test \
     ctest --preset linux.base.gcc_x86-64.all.relwithdebinfo -L privileged --output-on-failure
   ```

The default capabilities of a Docker container include those needed (`SETUID`, `SETGID`, `SETFCAP`): no option
such as `--privileged` is required.

The servers listen on ports reserved from 10000 (range 10000-10999, `ECF_TEST_PERSONA_PORT_BASE`).
