#!/bin/sh
# Builds install-web.js (the G2 browser installer's script) from src/app.js and Tango (MIT). Needs node; run once: npm ci
cd "$(dirname "$0")" && [ -d node_modules ] || npm ci --silent
exec npx esbuild src/app.js --bundle --format=iife --platform=browser --target=chrome100 --minify --legal-comments=eof --outfile=install-web.js
