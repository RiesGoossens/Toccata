#!/bin/sh
# Prints the text of the GitHub release for a version: its part of CHANGELOG.md, and how to install.
set -eu
version=$1
changes=$(awk -v name="## $version" '/^## /{on = $0 == name || index($0, name ":") == 1; next} on' "$(dirname "$0")/../CHANGELOG.md")
if [ -z "$changes" ]; then echo "CHANGELOG.md has nothing for $version." >&2; exit 1; fi
cat <<END
$changes

---

**To install**, download \`Toccata-$version-Setup.exe\` below and run it. You need 64-bit Windows 10 (1809 or newer) or Windows 11.
\`Toccata-$version-Windows.zip\` is the same without installing: unzip it and run \`Toccata.exe\`.

Windows may show "Windows protected your PC", because Toccata is not signed with a paid certificate. If you downloaded it from this page, choose **More info** and then **Run anyway**.
END
