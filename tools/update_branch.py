"""Select the test-only OTA endpoint; production builds always default to main."""
import os
Import("env")  # provided by PlatformIO / SCons
branch = os.environ.get("EASYSCREEN_UPDATE_BRANCH", "main")
if branch == "merge-test":
    env.Append(CPPDEFINES=["EASYSCREEN_MERGE_TEST"])
elif branch == "test-branch":
    env.Append(CPPDEFINES=["EASYSCREEN_TEST_BRANCH"])
elif branch != "main":
    raise ValueError("Unsupported EasyScreen update branch")
