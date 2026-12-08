# shellcheck shell=bash
# Shared helpers for wrapper scripts. ROOT must be set by the caller.

: "${ROOT:?ROOT must be set}"

export GID="${GID:-$(id -g)}"
SWITCH_SDK_IMAGE="${SWITCH_SDK_IMAGE:-jetforcegemini-nx-switch-sdk:20260219}"

# PC recomp tree (not this NX repo). Docker bind-mounts RecompiledFuncs/ and
# rsp/aspMain.cpp from here; the ROM stays on the host.
JFG_PC_RECOMP_DEFAULT="/run/media/gui/repo-linux/Jogos/N64Recomp_Jogos/artix/JetForceGemini/JetForceGemini-Recompiled"
export JFG_PC_RECOMP="${JFG_PC_RECOMP:-${JFG_PC_RECOMP_DEFAULT}}"

in_container() {
  [[ -n "${JFGNX_IN_CONTAINER:-}" ]] || [[ -f /.dockerenv ]]
}

in_switch_sdk() {
  [[ -n "${JFGNX_SWITCH_SDK:-}" ]]
}

recomp_mounts_ok() {
  [[ -d "${JFG_PC_RECOMP}/RecompiledFuncs" ]] \
    && [[ -f "${JFG_PC_RECOMP}/rsp/aspMain.cpp" ]] \
    && [[ -n "$(find "${JFG_PC_RECOMP}/RecompiledFuncs" -maxdepth 1 -name '*.c' -print -quit 2>/dev/null)" ]]
}

# Host-side mount points so Docker overlays files, not directories.
prepare_recomp_mount_points() {
  mkdir -p "${ROOT}/RecompiledFuncs" "${ROOT}/rsp"
  if [[ ! -e "${ROOT}/rsp/aspMain.cpp" ]]; then
    : > "${ROOT}/rsp/aspMain.cpp"
  fi
}

compose_files() {
  local files=(-f "${ROOT}/docker-compose.yml")
  if recomp_mounts_ok; then
    prepare_recomp_mount_points
    files+=(-f "${ROOT}/docker-compose.recomp.yml")
  fi
  printf '%s\n' "${files[@]}"
}

compose() {
  local files=()
  mapfile -t files < <(compose_files)
  docker compose "${files[@]}" --project-directory "${ROOT}" "$@"
}

# Extra -v flags for `docker run` (compose run --network is rejected on some hosts).
recomp_docker_run_volumes() {
  if ! recomp_mounts_ok; then
    return 0
  fi
  prepare_recomp_mount_points
  printf '%s\n' \
    -v "${JFG_PC_RECOMP}/RecompiledFuncs:/work/RecompiledFuncs:ro" \
    -v "${JFG_PC_RECOMP}/rsp/aspMain.cpp:/work/rsp/aspMain.cpp:ro"
}

die() {
  printf 'error: %s\n' "$*" >&2
  exit 1
}

require_cmd() {
  command -v "$1" >/dev/null 2>&1 || die "missing command: $1"
}
