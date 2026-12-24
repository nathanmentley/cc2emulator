#!/bin/sh

APP_DIR="/app/share/colorcue-emu"

if ! cd "$APP_DIR"; then
    echo "Failed to change directory to $APP_DIR" >&2
    exit 1
fi

echo "Launcher CWD: $(pwd)" >&2
echo "Config exists: $(test -f app.config && echo yes || echo no)" >&2

exec /app/bin/Compucolor.Impl.App.Gtk "$@"