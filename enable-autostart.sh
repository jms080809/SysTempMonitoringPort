#!/usr/bin/env bash
set -euo pipefail

APP_NAME="SysTempMonitoringPort"
SERVICE_NAME="sys-temp-monitoring-port.service"
UDEV_RULE_NAME="99-sys-temp-monitoring-port.rules"
VID="0145"
PID="1001"

MODE="user"
BIN_PATH=""
INSTALL_UDEV=1
ENABLE_LINGER=0

usage() {
    cat <<EOF
사용법: ./enable-autostart.sh [옵션]

옵션:
  --system         시스템 부팅 서비스로 등록 (/etc/systemd/system)
  --user           사용자 세션 서비스로 등록 (~/.config/systemd/user) [기본값]
  --bin <경로>     ${APP_NAME} 실행 파일 경로
  --linger         로그인하지 않은 상태에서도 --user 서비스 유지
  --no-udev        udev 규칙 생성/리로드 건너뛰기
  -h, --help       도움말 보기
EOF
}

while [[ $# -gt 0 ]]; do
    case "$1" in
        --system) MODE="system"; shift ;;
        --user) MODE="user"; shift ;;
        --bin) BIN_PATH="$2"; shift 2 ;;
        --linger) ENABLE_LINGER=1; shift ;;
        --no-udev) INSTALL_UDEV=0; shift ;;
        -h|--help) usage; exit 0 ;;
        *) echo "알 수 없는 옵션입니다: $1" >&2; usage; exit 1 ;;
    esac
done

need_sudo() {
    if [[ "$(id -u)" -eq 0 ]]; then
        "$@"
    elif command -v sudo >/dev/null 2>&1; then
        sudo "$@"
    else
        echo "오류: '$*' 실행을 위해 'sudo'가 필요합니다." >&2
        exit 1
    fi
}

if [[ -z "${BIN_PATH}" ]]; then
    if [[ "${MODE}" == "system" ]]; then
        BIN_PATH="/usr/local/bin/${APP_NAME}"
    else
        BIN_PATH="${HOME}/.local/bin/${APP_NAME}"
    fi
fi

if [[ ! -x "${BIN_PATH}" ]]; then
    echo "오류: 실행 파일을 찾을 수 없거나 실행 권한이 없습니다: ${BIN_PATH}" >&2
    exit 1
fi

if ! command -v systemctl >/dev/null 2>&1 || [[ ! -d /run/systemd/system ]]; then
    echo "오류: systemd가 활성화되어 있지 않습니다." >&2
    exit 1
fi

if [[ "${INSTALL_UDEV}" -eq 1 && -d /etc/udev/rules.d ]]; then
    tmp_rule="$(mktemp)"
    cat >"${tmp_rule}" <<EOF
SUBSYSTEM=="hidraw", ATTRS{idVendor}=="${VID}", ATTRS{idProduct}=="${PID}", MODE="0666", TAG+="uaccess"
EOF
    need_sudo install -m 0644 "${tmp_rule}" "/etc/udev/rules.d/${UDEV_RULE_NAME}"
    rm -f "${tmp_rule}"
    if command -v udevadm >/dev/null 2>&1; then
        need_sudo udevadm control --reload-rules
        need_sudo udevadm trigger --attr-match=idVendor="${VID}" --attr-match=idProduct="${PID}" || true
    fi
fi

if [[ "${MODE}" == "system" ]]; then
    tmp_unit="$(mktemp)"
    cat >"${tmp_unit}" <<EOF
[Unit]
Description=${APP_NAME} (IGUJU VENTI P5000L LCD Monitor)
After=local-fs.target systemd-udevd.service
Wants=systemd-udevd.service

[Service]
Type=simple
ExecStart=${BIN_PATH}
Restart=always
RestartSec=2

[Install]
WantedBy=multi-user.target
EOF
    need_sudo install -m 0644 "${tmp_unit}" "/etc/systemd/system/${SERVICE_NAME}"
    rm -f "${tmp_unit}"
    need_sudo systemctl daemon-reload
    need_sudo systemctl enable --now "${SERVICE_NAME}"
else
    mkdir -p "${HOME}/.config/systemd/user"
    cat >"${HOME}/.config/systemd/user/${SERVICE_NAME}" <<EOF
[Unit]
Description=${APP_NAME} (IGUJU VENTI P5000L LCD Monitor)
After=default.target

[Service]
Type=simple
ExecStart=${BIN_PATH}
Restart=always
RestartSec=2

[Install]
WantedBy=default.target
EOF
    systemctl --user daemon-reload
    systemctl --user enable --now "${SERVICE_NAME}"
    if [[ "${ENABLE_LINGER}" -eq 1 ]] && command -v loginctl >/dev/null 2>&1; then
        need_sudo loginctl enable-linger "${USER}"
    fi
fi