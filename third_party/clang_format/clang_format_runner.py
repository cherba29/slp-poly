import os
import sys

BUILD_WORKSPACE_DIRECTORY = "BUILD_WORKSPACE_DIRECTORY"

def execute():
  if not BUILD_WORKSPACE_DIRECTORY in os.environ:
    raise Exception(f"{BUILD_WORKSPACE_DIRECTORY} not defined")

  build_workspace_dir = os.environ[BUILD_WORKSPACE_DIRECTORY]
  src_dir = os.path.join(build_workspace_dir, "src")
  scan_root = src_dir if os.path.isdir(src_dir) else build_workspace_dir
  file_paths = []
  for root, subdirs, files in os.walk(scan_root):
    subdirs[:] = [
        d for d in subdirs
        if not d.startswith(".") and not d.startswith("bazel-")
    ]
    for file in files:
      if os.path.splitext(file)[1] in (".cpp", ".h"):
        file_paths.append(os.path.join(root, file))

  for file_path in file_paths:
    print(f"Running clang-format for: {file_path}")
    cmd = f"clang-format -style=file -i {file_path}"
    if os.system(cmd) != 0:
      raise Exception(f"Failed to run '{cmd}'")
  
if __name__ == "__main__":
  execute()
