"""Expose the FIRMWARE_VERSION environment variable to the project sources."""
import os

Import("env", "projenv")  # noqa: F821

version = os.environ.get("FIRMWARE_VERSION", "dev")
projenv.Append(  # noqa: F821
    CPPDEFINES=[("FIRMWARE_VERSION", env.StringifyMacro(version))]  # noqa: F821
)
