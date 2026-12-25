"""Expose the firmware version to the project sources.

Releases set the FIRMWARE_VERSION environment variable. Other builds describe the commit relative
to the last release: "1.1.0", "1.1.0-3-gabc1234" (3 commits later), "-dirty" with local changes.
"""
import os
import subprocess

Import("env", "projenv")  # noqa: F821


def describe_commit():
    try:
        result = subprocess.run(
            ["git", "describe", "--tags", "--match", "v*", "--dirty"],
            cwd=env.subst("$PROJECT_DIR"),  # noqa: F821
            capture_output=True,
            text=True,
            check=True,
        )
    except (OSError, subprocess.CalledProcessError):  # no git, no repository or no tags
        return "dev"
    return result.stdout.strip().removeprefix("v")


version = os.environ.get("FIRMWARE_VERSION") or describe_commit()
print(f"Firmware version: {version}")
projenv.Append(  # noqa: F821
    CPPDEFINES=[("FIRMWARE_VERSION", env.StringifyMacro(version))]  # noqa: F821
)
