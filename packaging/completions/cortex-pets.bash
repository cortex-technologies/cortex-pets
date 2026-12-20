_cortex_pets() {
    local cur="${COMP_WORDS[COMP_CWORD]}"
    local words=""
    local cmd=""
    local i
    local seen_positional=0
    local first_positional=""
    local used_json=0
    local used_remove=0
    local used_all=0

    if (( COMP_CWORD == 1 )); then
        words="start stop enable disable status show hide size demo setup help -h --help -V --version"
        COMPREPLY=( $(compgen -W "$words" -- "$cur") )
        return 0
    fi

    cmd="${COMP_WORDS[1]}"
    for (( i = 2; i < COMP_CWORD; i++ )); do
        case "${COMP_WORDS[i]}" in
            "")
                ;;
            --json)
                used_json=1
                ;;
            --remove)
                used_remove=1
                ;;
            --all)
                used_all=1
                ;;
            -*)
                ;;
            *)
                if (( seen_positional == 0 )); then
                    first_positional="${COMP_WORDS[i]}"
                fi
                seen_positional=1
                ;;
        esac
    done

    case "$cmd" in
        status)
            words="-h --help"
            if (( used_json == 0 )); then
                words="--json $words"
            fi
            ;;
        show | hide)
            if (( seen_positional == 0 )); then
                words="claude cmd -h --help"
            else
                words="-h --help"
            fi
            ;;
        size)
            if (( seen_positional == 0 )); then
                words="claude cmd 50 75 100 50% 75% 100% -h --help"
            elif [ "$first_positional" = "claude" ] || [ "$first_positional" = "cmd" ]; then
                words="50 75 100 50% 75% 100% -h --help"
            else
                words="-h --help"
            fi
            ;;
        setup)
            if (( seen_positional == 0 )); then
                words="claude cmd"
            fi
            if (( used_remove == 0 )); then
                words="$words --remove"
            fi
            if (( used_all == 0 )); then
                words="$words --all"
            fi
            words="$words -h --help"
            ;;
        help)
            if (( COMP_CWORD == 2 )); then
                words="start stop enable disable status show hide size demo setup help -h --help"
            else
                words="-h --help"
            fi
            ;;
        *)
            words="-h --help"
            ;;
    esac

    COMPREPLY=( $(compgen -W "$words" -- "$cur") )
}

complete -F _cortex_pets cortex-pets
