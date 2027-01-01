# empty terminal shell integration hooks
# Sourced by .zshenv for interactive shells.

path=("${${(%):-%x}:h:h}" $path)
source "${${(%):-%x}:h:h}/em"

_em_precmd_start() {
    local _em_last_exit=$?
    printf '\033]133;D;%d\007' "$_em_last_exit"
    printf '\033]7;file://%s\007' "$(_em_encode "$(_em_cwd)")"
    precmd_functions=(${precmd_functions:#_em_precmd_end} _em_precmd_end)
}

_em_cd() {
    local target='' ch=''
    while IFS= read -r -k 1 ch; do
        [[ "$ch" == $'\a' ]] && break
        target+="$ch"
    done
    if [[ -n "$target" ]]; then
        command -v cygpath >/dev/null 2>&1 && target="$(cygpath -u "$target")"
        builtin cd -- "$target" 2>/dev/null || return
        BUFFER=''
        CURSOR=0
        printf '\033]7;file://%s\007' "$(_em_encode "$(_em_cwd)")" > /dev/tty
        zle reset-prompt
    fi
}

_em_precmd_end() {
    printf '\033]133;A\007'
    if [[ "$PROMPT" != *$'\033]133;B\007'* ]]; then
        PROMPT+=$'%{\033]133;B\007%}'
    fi
    if ! zle -l _em_cd >/dev/null 2>&1; then
        zle -N _em_cd
    fi
    bindkey -M emacs '\e[2000~' _em_cd 2>/dev/null
    bindkey -M viins '\e[2000~' _em_cd 2>/dev/null
    bindkey -M vicmd '\e[2000~' _em_cd 2>/dev/null
    bindkey '\e[2000~' _em_cd 2>/dev/null
}

_em_preexec() {
    printf '\033]133;C;cmdline_url=%s\007' "$(_em_encode "$1")"
}

autoload -Uz add-zsh-hook
add-zsh-hook precmd _em_precmd_start
add-zsh-hook precmd _em_precmd_end
add-zsh-hook preexec _em_preexec
