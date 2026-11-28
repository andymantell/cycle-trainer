#!/bin/sh
# Stands in for a browser in strava_login_test: records the URL it was asked to open.
printf '%s\n' "$1" > "${FAKE_BROWSER_OUT:-/tmp/fake_browser_url}"
