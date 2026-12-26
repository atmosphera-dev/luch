#!/bin/sh
# Stands in for xdg-mime. Like the real one it saves through a second file and
# exits 0 even if that failed. STAND_IN_SKIPS names a type it does not save.
list=${XDG_CONFIG_HOME:-$HOME/.config}/mimeapps.list
case $1 in
default)
    app=$2
    shift 2
    {
        for type; do
            [ "$type" = "$STAND_IN_SKIPS" ] || echo "$type=$app"
        done
        [ ! -f "$list" ] || /bin/cat "$list"
    } >"$list.new" && /bin/mv "$list.new" "$list"
    ;;
query)
    [ -f "$list" ] || exit 0
    while IFS='=' read -r type app; do
        if [ "$type" = "$3" ]; then
            echo "$app"
            break
        fi
    done <"$list"
    ;;
esac
exit 0
