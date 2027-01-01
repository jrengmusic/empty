# empty terminal shell integration for bash - do not edit

if [[ -n "$EMPTY_BASH_INJECT" ]]; then
    unset EMPTY_BASH_INJECT

    if [[ -n "$EMPTY_BASH_UNEXPORT_HISTFILE" ]]; then
        export HISTFILE="$HOME/.bash_history"
        unset EMPTY_BASH_UNEXPORT_HISTFILE
    fi

    set +o posix

    if [[ -f "$HOME/.bashrc" ]]; then
        source "$HOME/.bashrc"
    fi

    unset ENV
fi

_em_directory="${BASH_SOURCE[0]}"
_em_directory="${_em_directory//\\//}"
if [[ "$_em_directory" == [A-Za-z]:/* ]]; then
    _em_drive="${_em_directory:0:1}"
    _em_rest="${_em_directory:2}"
    _em_directory="/${_em_drive,,}${_em_rest}"
    unset _em_drive _em_rest
fi
_em_directory="${_em_directory%/*}"
PATH="$_em_directory:$PATH"
source "$_em_directory/em"
unset _em_directory

_em_precmd_start() {
    local _em_exit=$?
    printf '\033]133;D;%d\007' "$_em_exit"
    printf '\033]7;file://%s\007' "$(_em_encode "$(_em_cwd)")"
}

_em_precmd_end() {
    printf '\033]133;A\007'
    if [[ "$PS1" != *'133;B'* ]]; then
        PS1+='\[\033]133;B\007\]'
    fi
}

_em_cd() {
    local target=''
    IFS= read -r -d $'\a' target < /dev/tty
    if [[ -n "$target" ]]; then
        command -v cygpath >/dev/null 2>&1 && target="$(cygpath -u "$target")"
        builtin cd -- "$target" 2>/dev/null || return
        READLINE_LINE=''
        READLINE_POINT=0
        printf '\033]7;file://%s\007' "$(_em_encode "$(_em_cwd)")" > /dev/tty
    fi
}

bind -m emacs -x '"\e[2000~": _em_cd' 2>/dev/null
bind -m vi-insert -x '"\e[2000~": _em_cd' 2>/dev/null
bind -m vi-command -x '"\e[2000~": _em_cd' 2>/dev/null

_em_preexec() {
    local last_cmd
    last_cmd=$(HISTTIMEFORMAT= builtin history 1)
    last_cmd="${last_cmd#*[[:digit:]]*[[:space:]]}"
    last_cmd="${last_cmd#"${last_cmd%%[![:space:]]*}"}"
    printf '\033]133;C;cmdline_url=%s\007' "$(_em_encode "$last_cmd")"
}

PS0='$(_em_preexec > /dev/tty)'
if [[ $(declare -p PROMPT_COMMAND 2>/dev/null) == "declare -a"* ]]; then
    PROMPT_COMMAND=(_em_precmd_start "${PROMPT_COMMAND[@]}" _em_precmd_end)
else
    PROMPT_COMMAND="_em_precmd_start${PROMPT_COMMAND:+;$PROMPT_COMMAND};_em_precmd_end"
fi
