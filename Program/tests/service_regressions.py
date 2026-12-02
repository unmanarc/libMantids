"""Exercise service lifecycle without changing installed services or /var files."""

import os
from pathlib import Path
import signal
import subprocess
import sys
import tempfile
import time


def require(result, message):
    """Fail with a concise regression description."""
    if not result:
        raise RuntimeError(message)


def wait_for(predicate, message):
    """Wait for bounded asynchronous startup or shutdown."""
    deadline = time.monotonic() + 4
    while time.monotonic() < deadline:
        if predicate():
            return
        time.sleep(0.01)
    raise RuntimeError(message)


def run(binary, directory, *arguments):
    """Start a fresh application and collect the original process's status."""
    environment = dict(os.environ, MANTIDS_TEST_DIR=str(directory))
    return subprocess.run([binary, *arguments], env=environment, capture_output=True, timeout=6)


def main(binary):
    """Check callbacks, daemon startup failures, locking and cleanup."""
    with tempfile.TemporaryDirectory(prefix="mantids-service-") as temporary:
        directory = Path(temporary)
        require(run(binary, directory, "invalid-input").returncode == 0, "invalid entry point input")
        require(run(binary, directory).returncode == 7, "foreground application return status")
        require((directory / "started").exists(), "foreground callback missing")
        (directory / "started").unlink()
        require(run(binary, directory, "--help").returncode == 0, "help failed")
        require(run(binary, directory, "--config-fail").returncode != 0, "configuration failure ignored")
        require(run(binary, directory, "--unknown").returncode != 0, "unknown option accepted")
        require(not (directory / "started").exists(), "startup called after early exit")
        if os.getuid() != 0:
            # Isolate user service output and invoke with a PATH-style argv[0].
            home = directory / "home"
            services = home / ".config/systemd/user"
            services.mkdir(parents=True)
            environment = dict(os.environ, HOME=str(home), MANTIDS_TEST_DIR=str(directory))
            installed = subprocess.run(
                ["service-fixture-from-PATH", "--install=fixture"], executable=binary,
                cwd=directory, env=environment, capture_output=True, timeout=6)
            require(installed.returncode == 0, "user service installation failed")
            service = (services / "fixture.service").read_text()
            require("ExecStart=" + str(Path(binary).resolve()) + " " in service, "service executable path missing")
            require("WantedBy=default.target\n" in service, "user service has an unavailable target")
            require("--install=" not in service and "--uninstall=" not in service, "installation options leaked into service")
        result = run(binary, directory / "missing", "--daemon")
        require(result.returncode != 0, "parent reported success after daemon lock failure")

        for iteration in range(4):
            case = directory / str(iteration)
            case.mkdir()
            pid_file = case / "pid"
            daemon_pid = None
            try:
                require(run(binary, case, "--daemon", "--wait").returncode == 0, "daemon startup failed")
                wait_for(lambda: (case / "started").exists() and pid_file.exists(), "daemon did not start")
                daemon_pid = int(pid_file.read_text())
                require(run(binary, case, "--daemon", "--wait").returncode != 0, "duplicate daemon reported success")
                os.kill(daemon_pid, signal.SIGTERM)
                wait_for(lambda: (case / "shutdown").exists() and not pid_file.exists(), "daemon shutdown cleanup failed")
                daemon_pid = None
                (case / "started").unlink()
                require(run(binary, case, "--daemon").returncode == 0, "daemon restart failed")
                # The finite daemon must also remove its PID file when _start returns.
                wait_for(lambda: (case / "started").exists() and not pid_file.exists(), "finite daemon retained PID file")
            finally:
                if daemon_pid is not None:
                    os.kill(daemon_pid, signal.SIGTERM)


if __name__ == "__main__":
    main(sys.argv[1])
