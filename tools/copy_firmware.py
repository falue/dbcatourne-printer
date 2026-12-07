# Copies every build to firmware.bin in the repo root: commit it with the code, the ESP installs it on boot.
import shutil
Import("env")


def copy(target, source, env):
    shutil.copy(str(target[0]), env.subst("$PROJECT_DIR/firmware.bin"))


env.AddPostAction("$BUILD_DIR/${PROGNAME}.bin", copy)
