"""Local-only integration tests; the fixture exposes no real device modules."""
import json
import math
import socket
import subprocess
import sys
import time
import urllib.error
import urllib.request


def main():
    fixture = sys.argv[1]
    with socket.socket() as sock:
        sock.bind(("127.0.0.1", 0))
        port = sock.getsockname()[1]
    server = subprocess.Popen([fixture, str(port)], stdout=subprocess.DEVNULL)
    base = f"http://127.0.0.1:{port}"

    def request(method, path, body=None, status=200):
        if body is not None and not isinstance(body, bytes):
            body = json.dumps(body).encode()
        req = urllib.request.Request(base + path, data=body, method=method,
                                     headers={"Content-Type": "application/json"})
        try:
            response = urllib.request.urlopen(req, timeout=3)
        except urllib.error.HTTPError as error:
            response = error
        with response:
            text = response.read().decode()
            assert response.code == status, (path, body, response.code, text)
            return json.loads(text)

    def finish(process_id):
        deadline = time.monotonic() + 5
        while time.monotonic() < deadline:
            info = request("GET", "/scheduler/runtime")
            if info["processId"] == process_id and info["stopped"] and script_status()["status"] == "Finished":
                assert info["finalMessage"] == "Successfully finished", info
                return info
            time.sleep(0.01)
        raise AssertionError("Script did not finish")

    def script_status():
        result = request("GET", "/scheduler/status")
        assert set(result) == {"name", "status"}, result
        assert isinstance(result["name"], str), result
        assert result["status"] in {
            "NoScript", "Ready", "Queued", "Running", "Stopping", "Finished", "Stopped", "Failed"
        }, result
        return result

    def wait_status(name, expected):
        deadline = time.monotonic() + 5
        while time.monotonic() < deadline:
            result = script_status()
            assert result["name"] == name, result
            if result["status"] == expected:
                return result
            time.sleep(0.01)
        raise AssertionError(f"Script {name} did not reach {expected}: {result}")

    def assert_variables(actual, expected):
        assert actual.keys() == expected.keys(), (actual, expected)
        for name, value in expected.items():
            # oatpp serializes doubles with 16 significant digits. Require double,
            # rather than float32, accuracy without assuming bit-exact JSON round trips.
            assert math.isclose(actual[name], value, rel_tol=1e-15, abs_tol=0), (name, actual, expected)

    try:
        deadline = time.monotonic() + 5
        while True:
            try:
                request("GET", "/recipes")
                break
            except urllib.error.URLError:
                assert server.poll() is None, "Fixture exited"
                if time.monotonic() >= deadline:
                    raise
                time.sleep(0.01)

        assert script_status() == {"name": "", "status": "NoScript"}
        source = "\n".join([
            "arg $cycles 2", "arg $delay 0", "arg $precise 1.2345678901234567", "main:",
            "    loop $cycles", "        wait $delay",
            '    print "cycles=$cycles; literal=\\$cycles; slash=\\\\"',
        ]) + "\n"
        defaults = {"cycles": 2, "delay": 0, "precise": 1.2345678901234567}
        request("PUT", "/recipes/test", {"content": source})
        assert_variables(request("GET", "/recipes/test")["variables"], defaults)
        request("POST", "/scheduler/recipe/test")
        assert script_status() == {"name": "test", "status": "Ready"}
        assert_variables(request("GET", "/scheduler/recipe")["variables"], defaults)
        for command in ['print "$missing"', 'display "$missing"', 'print "bad\\q"']:
            request("PUT", "/recipes/invalid_string", {"content": "main:\n    " + command + "\n"})
            request("POST", "/scheduler/recipe/invalid_string", status=400)
            assert request("GET", "/scheduler/recipe")["name"] == "test"
            assert script_status() == {"name": "test", "status": "Ready"}
        baseline = request("GET", "/scheduler/runtime")
        for body in [
            b"{", b"null", b"[]", {"variables": 3}, {"variables": None}, {"cycles": 4},
            {"variables": {"cycles": None}}, {"variables": {"cycles": True}},
            {"variables": {"cycles": "3"}}, {"variables": {"cycles": 1.5}},
            {"variables": {"cycles": -1}}, {"variables": {"delay": -1}},
            {"variables": {"unknown": 1}}, {"variables": {"$cycles": 1}},
            b'{"variables":{"cycles":1e999}}',
        ]:
            request("POST", "/scheduler/start", body, status=400)
            assert request("GET", "/scheduler/runtime")["processId"] == baseline["processId"]
            assert script_status() == {"name": "test", "status": "Ready"}

        for body, expected in [
            ({"variables": {"cycles": 4}}, 4),
            (None, 2), ({}, 2), ({"variables": {}}, 2),
        ]:
            process_id = request("POST", "/scheduler/start", body)["processId"]
            status = script_status()
            assert status["name"] == "test" and status["status"] in {"Queued", "Running", "Finished"}, status
            queued = request("GET", "/scheduler/runtime")
            assert queued["processId"] == process_id
            assert_variables(queued["variables"], dict(defaults, cycles=expected))
            finished = finish(process_id)
            assert finished["variables"] == queued["variables"]
            assert finished["output"][-1].endswith(f"cycles={expected}; literal=$cycles; slash=\\"), finished["output"]

        request("PUT", "/recipes/waiting", {"content": "main:\n    wait 30\n"})
        request("POST", "/scheduler/recipe/waiting")
        assert script_status() == {"name": "waiting", "status": "Ready"}
        request("POST", "/scheduler/start")
        wait_status("waiting", "Running")
        request("POST", "/scheduler/stop")
        assert script_status()["status"] in {"Stopping", "Stopped"}
        wait_status("waiting", "Stopped")
        request("POST", "/scheduler/start")
        request("POST", "/scheduler/stop")
        wait_status("waiting", "Stopped")

        request("PUT", "/recipes/failure", {"content": "main:\n    temperature 20\n"})
        request("POST", "/scheduler/recipe/failure")
        request("POST", "/scheduler/start")
        wait_status("failure", "Failed")

        subprocess.run([fixture, "--client", str(port)], check=True, timeout=15)
        print("REST variable and status tests passed")
    finally:
        server.terminate()
        try:
            server.wait(timeout=5)
        except subprocess.TimeoutExpired:
            server.kill()
            server.wait()


if __name__ == "__main__":
    main()
