# empty terminal shell integration - do not edit
# Restores original ZDOTDIR, sources real .zshenv, then loads hooks.

{
    if [[ -n "$EMPTY_ORIG_ZDOTDIR" ]]; then
        export ZDOTDIR="$EMPTY_ORIG_ZDOTDIR"
        unset EMPTY_ORIG_ZDOTDIR
    else
        unset ZDOTDIR
    fi

    if [[ -f "${ZDOTDIR:-$HOME}/.zshenv" ]]; then
        source "${ZDOTDIR:-$HOME}/.zshenv"
    fi
} always {
    if [[ -o interactive ]]; then
        source "${${(%):-%x}:h}/empty-integration"
    fi
}
