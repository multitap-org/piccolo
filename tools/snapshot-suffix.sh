#!/bin/sh
# The version suffix of a build of main or dev, which the releases server
# signs (release.yml): <channel>.<commit date, UTC, YYYYMMDD>.<commit's
# first 7>, the channel `snapshot` for main and `dev` for dev (Andrés,
# 2026-12-18). The same in every job of a run (a called workflow sees the
# caller's GITHUB_REF). CI writes it into .multitap-version-suffix, which
# hosts-common's multitap_version reads.
set -eu
channel=snapshot
if [ "${GITHUB_REF:-}" = refs/heads/dev ]; then
    channel=dev
fi
date=$(TZ=UTC git log -1 --format=%cd --date=format-local:%Y%m%d)
commit=$(git rev-parse HEAD | cut -c 1-7)
echo "$channel.$date.$commit"
