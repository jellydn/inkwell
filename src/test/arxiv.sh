#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT HUP INT TERM
cd "$WORK"
cat > worker <<'SH'
#!/bin/sh
if [ "$1" = search ]; then exec sleep 10; fi
printf '1706.03762\tFirst\tAuthor\t2017-06-01\tFirst abstract\n'
printf 'hep-th/9901001\tSecond\tAuthor\t1999-01-01\tSecond abstract\n'
exit 2
SH
chmod +x worker
# A stand-in for the EPUB converter in arxiv.conf, on a free local port.
cat > converter.py <<'PY'
import http.server, io, sys, zipfile
epub = io.BytesIO()
with zipfile.ZipFile(epub, "w") as z:
    z.writestr(zipfile.ZipInfo("mimetype"), "application/epub+zip")
    z.writestr("META-INF/container.xml", "<container/>", zipfile.ZIP_DEFLATED)
answers = {
    "/arxiv/1706.03762.epub": (200, epub.getvalue()),
    "/arxiv/hep-th/9901001.epub": (200, b"<html>Not an EPUB</html>"),
    "/arxiv/2002.00002.epub": (302, b""),
    "/arxiv/2003.00003.epub": (200, epub.getvalue()[:58]),
}
class H(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        with open("requests.log", "a") as log:
            log.write("%s auth=%s\n" % (self.path, self.headers.get("Authorization", "-")))
        code, body = answers.get(self.path, (404, b"no EPUB for this paper\n"))
        self.send_response(code)
        if code == 302: self.send_header("Location", "/elsewhere")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)
    def log_message(self, *a): pass
s = http.server.HTTPServer(("127.0.0.1", 0), H)
open("port", "w").write(str(s.server_port))
s.serve_forever()
PY
: > requests.log
python3 converter.py & CONVERTER=$!
trap 'kill $CONVERTER 2>/dev/null; rm -rf "$WORK"' EXIT HUP INT TERM
for i in $(seq 50); do [ -s port ] && break; sleep 0.1; done
mkdir -p arxiv linux
${CC:-cc} -std=gnu11 -O1 -g -Wall -Wno-unused-function -Wno-unused-variable -fno-omit-frame-pointer \
    -fsanitize=address,undefined -I"$ROOT/third_party/stb" "-DADIR=\"$WORK/arxiv\"" "-DCONF=\"$WORK/linux/arxiv.conf\"" \
    "$ROOT/src/test/arxiv.c" -lm -o test
mkdir curl-home
printf "location\n" > curl-home/.curlrc
PORT=$(cat port) CURL_HOME="$WORK/curl-home" ASAN_OPTIONS=detect_leaks=1 ./test
# What the converter saw: each paper once, the token only where it was set,
# and no request to where the redirect pointed.
expected="/arxiv/1706.03762.epub auth=Bearer s3cret
/arxiv/hep-th/9901001.epub auth=-
/arxiv/2001.01234.epub auth=-
/arxiv/2002.00002.epub auth=Bearer s3cret
/arxiv/2003.00003.epub auth=Bearer s3cret"
[ "$(cat requests.log)" = "$expected" ] || { echo "FAIL converter requests:"; cat requests.log; exit 1; }
echo "PASS arXiv EPUB requests reach only the converter, with the token only when set"
python3 "$ROOT/src/test/arxiv.py"
