"""Compile only the HAL backends of the platform the env builds for.

`lib/oat-hal` carries one backend directory per platform (`hal/avr/`, `hal/esp32/`,
`hal/rp2040/`) so that every header stays reachable from every board — the layer is one
library, not one per chip. A backend's sources may only be compiled by the platform they
belong to, and `build_src_filter` in platformio.ini cannot reach a library's sources, so the
selection is made here with a build middleware. A source the middleware returns `None` for is
skipped; the headers of that backend stay on the include path, exactly as they were when the
layers lived under `src/`.
"""

Import("env")

PLATFORM_BACKENDS = {
    "atmelavr": "avr",
    "espressif32": "esp32",
    "raspberrypi": "rp2040",
}
BACKEND_DIRS = ("avr", "esp32", "rp2040")
BACKEND_MARKER = "/oat-hal/src/hal/"

selected = PLATFORM_BACKENDS.get(env.subst("$PIOPLATFORM"))


def select_backend(node):
    path = str(node).replace("\\", "/")
    if BACKEND_MARKER in path:
        for backend in BACKEND_DIRS:
            if backend != selected and f"{BACKEND_MARKER}{backend}/" in path:
                return None
    return node


env.AddBuildMiddleware(select_backend, "*.cpp")
