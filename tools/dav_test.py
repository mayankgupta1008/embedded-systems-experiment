"""WebDAV smoke test for the photodrive firmware. Usage: python -I dav_test.py <host> [MB]"""
import base64, hashlib, http.client, os, pathlib, re, socket, sys, time

host = sys.argv[1]
mb = int(sys.argv[2]) if len(sys.argv) > 2 else 20
secrets = dict(re.findall(r'#define\s+(DRIVE_\w+)[\s\\]+"(.*)"', (pathlib.Path(__file__).parents[1] / "include/secrets.hpp").read_text()))
login = "Basic " + base64.b64encode(f"{secrets['DRIVE_USER']}:{secrets['DRIVE_PASS']}".encode()).decode()


def req(method, path, body=None, headers=None):
    c = http.client.HTTPConnection(host, 80, timeout=600)  # py3.5+: sendall timeout = whole upload
    c.request(method, path, body=body, headers={"Authorization": login, **(headers or {})})
    r = c.getresponse()
    data = r.read()
    c.close()
    return r.status, dict(r.getheaders()), data


def check(name, cond, extra="", soft=False):
    print(("PASS " if cond else "WARN " if soft else "FAIL ") + name + (" | " + extra if extra else ""))
    if not cond and not soft:
        sys.exit(1)


s, h, _ = req("OPTIONS", "/")
check("OPTIONS", s == 200 and h.get("DAV") == "1", f"{s} DAV={h.get('DAV')}")

for m in ("GET", "HEAD", "PROPFIND", "PUT", "MKCOL", "MOVE", "DELETE"):
    s, _, _ = req(m, "/davtest_login", headers={"Authorization": "Basic wrong"})
    check(f"{m} with a wrong password -> 401", s == 401, str(s))
req("DELETE", "/davtest")  # leftovers from an earlier run
s, _, _ = req("MKCOL", "/davtest")
check("MKCOL /davtest", s == 201, str(s))
s, _, _ = req("MKCOL", "/davtest")
check("MKCOL again -> 405", s == 405, str(s))
s, _, _ = req("MKCOL", "/nope/sub")
check("MKCOL missing parent -> 409", s == 409, str(s))

data = os.urandom(mb * 1024 * 1024)
t = time.time()
s, _, _ = req("PUT", "/davtest/test.bin", body=data, headers={"Content-Type": "application/octet-stream"})
dt = time.time() - t
check(f"PUT {mb}MB", s == 201, f"{s}, {dt:.1f}s = {len(data) / 1024 / dt:.0f} KB/s")

s, _, x = req("PROPFIND", "/davtest", headers={"Depth": "1"})
x = x.decode()
check("PROPFIND depth 1", s == 207 and "<D:href>/davtest/test.bin</D:href>" in x
      and f"<D:getcontentlength>{len(data)}</D:getcontentlength>" in x, str(s))
check("PROPFIND lastmodified is 2026 (SNTP clock)", "2026" in x, re.findall(r"<D:getlastmodified>([^<]+)", x)[-1], soft=True)

t = time.time()
s, _, back = req("GET", "/davtest/test.bin")
dt = time.time() - t
check("GET back, SHA-256 match", s == 200 and hashlib.sha256(back).digest() == hashlib.sha256(data).digest(),
      f"{s}, {dt:.1f}s = {len(back) / 1024 / dt:.0f} KB/s")

s, _, _ = req("MOVE", "/davtest/test.bin", headers={"Destination": f"http://{host}/davtest/renamed%20file.bin"})
check("MOVE (rename, space in name)", s == 201, str(s))
check("HEAD old name -> 404", req("HEAD", "/davtest/test.bin")[0] == 404)
check("HEAD new name -> 200", req("HEAD", "/davtest/renamed%20file.bin")[0] == 200)

long_name = "IMG_20261210_123456 very long file name for LFN check.jpg"
photo = "/davtest/" + long_name.replace(" ", "%20")
s, _, _ = req("PUT", photo, body=b"hello")
s2, _, x = req("PROPFIND", "/davtest", headers={"Depth": "1"})
check("PUT long name + PROPFIND shows it", s == 201 and long_name.replace(" ", "%20") in x.decode(), f"{s} {s2}")

with socket.create_connection((host, 80), timeout=60) as c:  # upload of the same name, breaks after 4 of 1000 bytes
    c.sendall(f"PUT {photo} HTTP/1.1\r\nHost: {host}\r\nAuthorization: {login}\r\nContent-Length: 1000\r\n\r\nhalf".encode())
    c.shutdown(socket.SHUT_WR)
    c.recv(100)  # wait until the server has noticed
s, _, x = req("GET", photo)
check("broken upload keeps the old file", s == 200 and x == b"hello", str(s))
s, _, _ = req("PUT", photo, body=b"new")
check("PUT over an existing file -> 204, new content", s == 204 and req("GET", photo)[2] == b"new", str(s))
check("no .uploading file left", b".uploading" not in req("GET", "/davtest")[2])

s, _, _ = req("PUT", "/davtest/test.bin/../../x", body=b"x")
check("path with .. rejected", s == 400, str(s))

s, _, _ = req("DELETE", "/davtest")
check("DELETE folder (recursive)", s == 204, str(s))
check("PROPFIND deleted folder -> 404", req("PROPFIND", "/davtest", headers={"Depth": "0"})[0] == 404)
s, _, x = req("GET", "/")
check("GET / listing", s == 200, x.decode().strip().replace("\n", " | ")[:200])
print("ALL PASS")
