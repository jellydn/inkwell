"""Host test for inkwell-apps against file:// catalogs in a scratch root:
review flags, edition and board filtering, SHA-256 checks, archive
traversal and links, owned paths, collisions, and that remove and update
touch only what the record lists. Usage: apps.py <inkwell-apps> <scratch>"""
import fcntl, hashlib, io, json, os, stat, subprocess, sys, tarfile, zipfile

TOOL, W = sys.argv[1], sys.argv[2]
R = W + "/root"
DL = W + "/dl"
checks = 0


def check(ok, what):
    global checks
    checks += 1
    if not ok:
        sys.exit("FAIL: " + what)


def run(*args):
    p = subprocess.run([sys.executable, "-I", TOOL, *args], env=dict(os.environ, INKWELL_APPS_ROOT=R),
                       capture_output=True, text=True)
    return p.returncode, p.stdout + p.stderr


def put(path, data, mode=0o644):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as f:
        f.write(data)
    os.chmod(path, mode)
    return path


def sha(data):
    return hashlib.sha256(data).hexdigest()


def rd(p):
    with open(R + p, "rb") as f:
        return f.read()


def catalog(name, manifests):
    base = "%s/%s" % (W, name)
    put(base + "/index", "\n".join(manifests).encode())
    for app_id, text in manifests.items():
        put("%s/%s/manifest" % (base, app_id), text.encode())
    return "file://" + base


def zip_of(members, links=()):
    b = io.BytesIO()
    with zipfile.ZipFile(b, "w") as z:
        for name, data, mode in members:
            i = zipfile.ZipInfo(name)
            i.external_attr = (stat.S_IFREG | mode) << 16
            z.writestr(i, data)
        for name, target in links:
            i = zipfile.ZipInfo(name)
            i.external_attr = (stat.S_IFLNK | 0o777) << 16
            z.writestr(i, target)
    return b.getvalue()


def tar_with_link():
    b = io.BytesIO()
    with tarfile.open(fileobj=b, mode="w:gz") as t:
        i = tarfile.TarInfo("app/evil")
        i.type, i.linkname = tarfile.SYMTYPE, "/etc/own/apps"
        t.addfile(i)
    return b.getvalue()


HOME = "Browser|globe|/usr/local/bin/browser\nTouchpad|touchpad|/usr/local/bin/touchpad\n"
put(R + "/etc/own/apps", HOME.encode())
put(R + "/proc/device-tree/compatible", b"fsl,imx6sll\0")

tp, hid = b"\x7fELF touchpad v1", b"#!/bin/sh\necho hid\n"
put(DL + "/touchpad", tp)
put(DL + "/usb-hid", hid)


def tp_manifest(version="1", files=None, home="Touch|touchpad|/usr/local/apps/tp/touchpad", extra=""):
    files = files or [("/usr/local/apps/tp/touchpad", "755", tp, "touchpad"),
                      ("/usr/local/apps/tp/usb-hid", "755", hid, "usb-hid")]
    lines = ["inkwell-app 1", "id tp", "name Touch", "version " + version, "editions common pw4", "boards pw4",
             "source https://example.com/src", "provenance built from source", "licence MIT",
             "needs usb-port unloads USB networking"]
    lines += ["file %s %s %s file://%s/%s" % (d, m, sha(data), DL, n) for d, m, data, n in files]
    lines += ["home " + home] if home else []
    return "\n".join(lines) + "\n" + extra


reviewed = catalog("reviewed", {"tp": tp_manifest()})
put(R + "/etc/own/catalog", (reviewed + "\n").encode())

# Review first: install needs --yes, and show says where it comes from.
rc, out = run("install", "tp")
check(rc == 1 and "--yes" in out and not os.path.exists(R + "/usr/local/apps/tp"), "install without --yes does nothing")
rc, out = run("show", "tp")
check(rc == 0 and "/usr/local/apps/tp/usb-hid (755)" in out and "usb-port" in out and "NOT REVIEWED" not in out,
      "show lists every file, the needs and a reviewed catalog")

# Board filtering: a PW3 may not install a PW4-only app.
put(R + "/proc/device-tree/compatible", b"fsl,imx6sl\0")
rc, out = run("install", "tp", "--yes")
check(rc == 1 and "not for this Kindle" in out, "a pw4 board app is refused on a PW3")
put(R + "/proc/device-tree/compatible", b"fsl,imx6sll\0")

# The core already has a Touchpad on the home screen: the label collides.
put(R + "/etc/own/catalog", (catalog("c1", {"tp": tp_manifest(home="Touchpad|touchpad|/usr/local/apps/tp/touchpad")}) + "\n").encode())
rc, out = run("install", "tp", "--yes")
check(rc == 1 and "home screen already has" in out and not os.path.exists(R + "/usr/local/apps/tp/touchpad"),
      "a home label the core uses is refused before any file is written")

# A changed download is refused, and nothing is written or recorded.
put(R + "/etc/own/catalog", (reviewed + "\n").encode())
put(DL + "/usb-hid", b"tampered")
rc, out = run("install", "tp", "--yes")
check(rc == 1 and "SHA-256" in out, "a file that does not match its SHA-256 is refused")
check(not os.path.exists(R + "/usr/local/apps/tp") and not os.path.exists(R + "/etc/own/installed/tp")
      and rd("/etc/own/apps").decode() == HOME, "a refused install leaves no file, record or home line")
check(not os.path.exists(R + "/mnt/us/linux/.apps-stage/tp"), "a refused install leaves no staged download")
put(DL + "/usb-hid", hid)

# Install: the files with their modes, one home line, an exact record.
rc, out = run("install", "tp", "--yes")
check(rc == 0, "install: " + out)
check(rd("/usr/local/apps/tp/touchpad") == tp and os.stat(R + "/usr/local/apps/tp/usb-hid").st_mode & 0o777 == 0o755,
      "the files land with their modes")
check(rd("/etc/own/apps").decode() == HOME + "Touch|touchpad|/usr/local/apps/tp/touchpad\n", "one home line is added")
rec = json.loads(rd("/etc/own/installed/tp"))
check(rec["state"] == "installed" and rec["files"] == {"/usr/local/apps/tp/touchpad": sha(tp), "/usr/local/apps/tp/usb-hid": sha(hid)},
      "the record lists exactly the files and their hashes")
rc, out = run("install", "tp", "--yes")
check(rc == 1 and "use update" in out, "a second install is refused")

# Update: a dropped file goes, a changed one is replaced, the home line moves.
tp2 = b"\x7fELF touchpad v2"
put(DL + "/touchpad2", tp2)
put(R + "/etc/own/catalog", (catalog("c2", {"tp": tp_manifest(
    "2", files=[("/usr/local/apps/tp/touchpad", "755", tp2, "touchpad2")], home="Touch|touchpad|/usr/local/apps/tp/touchpad --v2")}) + "\n").encode())
rc, out = run("update", "tp", "--yes")
check(rc == 0 and rd("/usr/local/apps/tp/touchpad") == tp2 and not os.path.exists(R + "/usr/local/apps/tp/usb-hid"),
      "update replaces a changed file and deletes a dropped one")
check(rd("/etc/own/apps").decode() == HOME + "Touch|touchpad|/usr/local/apps/tp/touchpad --v2\n", "update swaps the home line")

# Remove deletes only what it recorded, as it was installed.
put(R + "/usr/local/apps/tp/notes.txt", b"the owner's")
rc, out = run("remove", "tp")
check(rc == 0 and not os.path.exists(R + "/usr/local/apps/tp/touchpad") and rd("/usr/local/apps/tp/notes.txt") == b"the owner's",
      "remove keeps a file the app's folder got later")
check(rd("/etc/own/apps").decode() == HOME and not os.path.exists(R + "/etc/own/installed/tp"),
      "remove takes back only its home line and its record")

# Paths: nothing outside the app's own folders, and never a reserved drive folder.
for bad, why in [("/usr/local/bin/touchpad", "a core path"), ("/usr/local/apps/other/x", "another app's folder"),
                 ("/usr/local/apps/tp/../../bin/x", "a .. path")]:
    put(R + "/etc/own/catalog", (catalog("bad", {"tp": tp_manifest(files=[(bad, "755", tp, "touchpad")])}) + "\n").encode())
    rc, out = run("install", "tp", "--yes")
    check(rc == 1 and not os.path.exists(R + "/usr/local/bin/touchpad"), "refuses " + why)
put(R + "/etc/own/catalog", (catalog("own", {"tp": tp_manifest(extra="owns /mnt/us/linux\n")}) + "\n").encode())
check(run("show", "tp")[0] == 1, "an app may not own linux/ on the drive")

# Archives: only the extract prefix is unpacked; links and .. are refused.
reader = zip_of([("reader/run.sh", b"#!/bin/sh\n", 0o755), ("reader/data/a.txt", b"a", 0o644),
                 ("documents/Reader.sh", b"stock UI", 0o755)])


def reader_manifest(data, name="reader.zip"):
    put(DL + "/" + name, data)
    return "\n".join(["inkwell-app 1", "id reader", "name Reader", "version 1", "source https://example.com",
                      "provenance a release", "owns /mnt/us/reader",
                      "archive %s file://%s/%s" % (sha(data), DL, name), "extract reader/ /mnt/us/reader/",
                      "home Reader|book|sh /mnt/us/reader/run.sh"]) + "\n"


owner = catalog("owner", {"reader": reader_manifest(reader)})
put(R + "/mnt/us/linux/catalogs", (owner + "\n").encode())
rc, out = run("show", "reader")
check(rc == 0 and "NOT REVIEWED BY INKWELL" in out, "an owner-added catalog is marked unreviewed")
rc, out = run("install", "reader", "--yes")
check(rc == 1 and "--unreviewed" in out, "an unreviewed app needs --unreviewed")

put(R + "/mnt/us/reader/run.sh", b"the owner's own copy")
rc, out = run("install", "reader", "--yes", "--unreviewed")
check(rc == 1 and "already exists" in out and rd("/mnt/us/reader/run.sh") == b"the owner's own copy",
      "an existing file the app did not install is never replaced")
os.remove(R + "/mnt/us/reader/run.sh")

rc, out = run("install", "reader", "--yes", "--unreviewed")
check(rc == 0 and os.stat(R + "/mnt/us/reader/run.sh").st_mode & 0o111 and rd("/mnt/us/reader/data/a.txt") == b"a",
      "archive members under the prefix land, with their exec bit")
check(not os.path.exists(R + "/mnt/us/documents"), "members outside the extract prefix are left out")

# The Apps screen reads list --plain: id, catalog version, name, installed
# version, reviewed. An installed app no catalog offers stays removable.
put(R + "/etc/own/catalog", (reviewed + "\n").encode())
rc, out = run("list", "--plain")
rows = sorted(l.split("\t") for l in out.splitlines())
check(rc == 0 and rows == [["reader", "1", "Reader", "1", "0"], ["tp", "1", "Touch", "", "1"]],
      "list --plain gives each app's versions and review state: %r" % rows)
put(R + "/mnt/us/linux/catalogs", b"")
rc, out = run("list", "--plain")
check(["reader", "", "Reader", "1", "0"] in [l.split("\t") for l in out.splitlines()],
      "an installed app in no catalog is still listed")
put(R + "/mnt/us/linux/catalogs", (owner + "\n").encode())
put(R + "/mnt/us/reader/state/position.json", b"page 42")
rc, out = run("remove", "reader")
check(rc == 0 and rd("/mnt/us/reader/state/position.json") == b"page 42" and not os.path.exists(R + "/mnt/us/reader/run.sh"),
      "remove keeps the app's reading state on the drive")
os.remove(R + "/mnt/us/reader/state/position.json")

for data, why in [(zip_of([("reader/../../etc/own/apps", b"x", 0o644)]), "a .. member"),
                  (zip_of([("reader/ok", b"x", 0o644)], links=[("reader/link", "/etc/own/apps")]), "a symlink in a zip"),
                  (tar_with_link(), "a symlink in a tar")]:
    put(R + "/mnt/us/linux/catalogs", (catalog("evil", {"reader": reader_manifest(data, "evil")}) + "\n").encode())
    rc, out = run("install", "reader", "--yes", "--unreviewed")
    check(rc == 1 and "unsafe archive member" in out and rd("/etc/own/apps").decode() == HOME, "refuses " + why)

# Two apps may not own the same folder.
put(R + "/mnt/us/linux/catalogs", (owner + "\n").encode())
check(run("install", "reader", "--yes", "--unreviewed")[0] == 0, "reinstall after remove")
clash = reader_manifest(reader).replace("id reader", "id reader2").replace("home Reader|", "home Reader2|").replace("run.sh\n", "run.sh x\n")
put(R + "/mnt/us/linux/catalogs", (catalog("clash", {"reader2": clash}) + "\n").encode())
rc, out = run("install", "reader2", "--yes", "--unreviewed")
check(rc == 1 and "already owns" in out, "a folder another app owns is refused")

# The drive is FAT: another case of the same folder is the same folder.
upper = clash.replace("id reader2", "id reader3").replace("Reader2|", "Reader3|").replace("/mnt/us/reader", "/mnt/us/READER")
put(R + "/mnt/us/linux/catalogs", (catalog("upper", {"reader3": upper}) + "\n").encode())
rc, out = run("install", "reader3", "--yes", "--unreviewed")
check(rc == 1 and "already owns" in out, "a folder another app owns is refused in another case")
for owns, why in [("owns /mnt/us/Documents\n", "a reserved folder in another case"),
                  ("owns /mnt/us/a\nowns /mnt/us/b\n", "two folders on the drive")]:
    put(R + "/etc/own/catalog", (catalog("own2", {"tp": tp_manifest(extra=owns)}) + "\n").encode())
    check(run("show", "tp")[0] == 1, "an app may not own " + why)

# An ID is checked before any path is built from it.
for bad in ("../../etc/own/apps", "Tp", "-x"):
    rc, out = run("remove", bad)
    check(rc == 1 and "bad app id" in out, "the id %r is refused" % bad)
check(rd("/etc/own/apps").startswith(HOME.encode()), "a bad id touches nothing")

# A link left at a fixed temporary name is never followed.
put(R + "/etc/own/catalog", (reviewed + "\n").encode())
victim = put(W + "/victim", b"keep")
os.symlink(victim, R + "/usr/local/apps/tp/touchpad.inkwell-new")
rc, out = run("install", "tp", "--yes")
check(rc == 0 and open(victim, "rb").read() == b"keep" and rd("/usr/local/apps/tp/touchpad") == tp,
      "a link at a temporary name is not written through: " + out)
os.remove(R + "/usr/local/apps/tp/touchpad.inkwell-new")
check(not [n for n in os.listdir(R + "/usr/local/apps/tp") if n.startswith(".inkwell-")], "no temporary file is left")

# An update never replaces a file the owner changed after the install.
v2 = catalog("c3", {"tp": tp_manifest("2")})
put(R + "/etc/own/catalog", (v2 + "\n").encode())
put(R + "/usr/local/apps/tp/usb-hid", b"the owner's edit", 0o755)
rc, out = run("update", "tp", "--yes")
check(rc == 1 and "changed after it was installed" in out and rd("/usr/local/apps/tp/usb-hid") == b"the owner's edit",
      "an update refuses to replace a file the owner changed")
put(R + "/usr/local/apps/tp/usb-hid", hid, 0o755)

# Confirmation binds to the catalog and manifest that show printed.
rc, out = run("show", "tp")
digest = [l.split()[1] for l in out.splitlines() if l.startswith("confirm:")]
check(rc == 0 and len(digest) == 1 and len(digest[0]) == 64, "show prints the digest to confirm")
rc, out = run("update", "tp", "--yes", "--expect=" + "0" * 64)
check(rc == 1 and "changed since it was shown" in out and json.loads(rd("/etc/own/installed/tp"))["version"] == "1",
      "an install of anything but what was shown is refused")
put(R + "/etc/own/catalog", (catalog("c3b", {"tp": tp_manifest("2")}) + "\n").encode())
rc, out = run("update", "tp", "--yes", "--expect=" + digest[0])
check(rc == 1 and "changed since it was shown" in out, "the same manifest from another catalog is another digest")
put(R + "/etc/own/catalog", (v2 + "\n").encode())
rc, out = run("update", "tp", "--yes", "--expect=" + digest[0])
check(rc == 0 and json.loads(rd("/etc/own/installed/tp"))["version"] == "2", "the shown manifest installs: " + out)

# One install, update or remove at a time.
os.makedirs(R + "/run", exist_ok=True)
with open(R + "/run/inkwell-apps.lock", "a") as lock:
    fcntl.flock(lock, fcntl.LOCK_EX)
    rc, out = run("remove", "tp")
check(rc == 1 and "another inkwell-apps is running" in out and os.path.exists(R + "/etc/own/installed/tp"),
      "a second inkwell-apps waits for the lock")

# Remove checks every recorded path against the app's folders.
rec = json.loads(rd("/etc/own/installed/tp"))
rec["files"]["/etc/own/apps"] = sha(rd("/etc/own/apps"))
put(R + "/etc/own/installed/tp", json.dumps(rec).encode())
rc, out = run("remove", "tp")
check(rc == 0 and os.path.exists(R + "/etc/own/apps") and not os.path.exists(R + "/usr/local/apps/tp/touchpad"),
      "remove never deletes a recorded path outside the app's folders")

# A record left by a power cut during an update has both hashes, and
# remove still finds a file that is still the old version.
check(run("install", "tp", "--yes")[0] == 0, "install again")
rec = json.loads(rd("/etc/own/installed/tp"))
rec["state"] = "installing"
rec["old_files"] = {"/usr/local/apps/tp/touchpad": [sha(tp)]}
rec["files"]["/usr/local/apps/tp/touchpad"] = sha(b"the new version, never written")
rec["old_home"] = rec["home"]
rec["home"] = "New Touch|touchpad|/usr/local/apps/tp/touchpad"
put(R + "/etc/own/installed/tp", json.dumps(rec).encode())
check(run("update", "tp", "--yes")[0] == 1, "an interrupted update must be removed before retry")
rc, out = run("remove", "tp")
check(rc == 0 and not os.path.exists(R + "/usr/local/apps/tp/touchpad"), "remove finds a file by its old hash")
check(rec["old_home"].encode() not in rd("/etc/own/apps"), "remove clears the old home line after an interrupted update")

# FAT aliases must never refer to two payloads or reserved folders.
put(R + "/etc/own/catalog", (catalog("dot", {"tp": tp_manifest(extra="owns /mnt/us/Documents.\n")}) + "\n").encode())
check(run("show", "tp")[0] == 1, "a trailing dot may not alias a reserved folder")
case_files = [("/mnt/us/touch/Run", "755", tp, "touchpad"), ("/mnt/us/touch/run", "755", hid, "usb-hid")]
put(R + "/etc/own/catalog", (catalog("fat", {"tp": tp_manifest(files=case_files, extra="owns /mnt/us/touch\n")}) + "\n").encode())
rc, out = run("install", "tp", "--yes")
check(rc == 1 and "two files go to" in out, "case variants of a FAT file collide")

# A stale temporary record from a power cut is ignored.
put(R + "/etc/own/installed/.inkwell-stale", b"unfinished")
put(R + "/etc/own/catalog", (reviewed + "\n").encode())
check(run("list", "--plain")[0] == 0, "temporary record names are ignored")

# Home has room for twenty icons; do not silently install an invisible app.
before = rd("/etc/own/apps")
put(R + "/etc/own/apps", b"".join(("App%d|book|/bin/a%d\n" % (i, i)).encode() for i in range(20)))
rc, out = run("install", "tp", "--yes")
check(rc == 1 and "home has 20 apps" in out, "a full home refuses another icon")
put(R + "/etc/own/apps", before)

print("PASS apps: %d checks" % checks)
