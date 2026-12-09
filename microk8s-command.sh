#!/usr/bin/env bash
# グループ追加前から動いているシェルでも、新しいmicrok8s権限を使う。
# 他のスクリプトから source して利用する。
microk8s_command() {
    if [[ " $(id -nG) " == *" microk8s "* ]]; then
        microk8s "$@"
    else
        local command_line
        printf -v command_line '%q ' microk8s "$@"
        sg microk8s -c "$command_line"
    fi
}

