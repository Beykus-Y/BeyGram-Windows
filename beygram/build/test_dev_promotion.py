import importlib.util
import io
import json
import pathlib
import unittest
import urllib.error
import zipfile
from unittest.mock import patch

SOURCE = pathlib.Path(__file__).with_name("verify-dev-promotion.py")
SPEC = importlib.util.spec_from_file_location("verify_dev_promotion", SOURCE)
gate = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(gate)

HEAD, BASE, MERGE, TREE = (letter * 40 for letter in "abce")
RUN = 100
ATTEMPT = 2
WORKFLOW_ID = 52
TAG = "desktop-dev-31"
PACKAGE = b"mock smoke-tested package bytes"
SUMS = (gate.sha256(PACKAGE)[7:] + "  " + gate.ZIP_NAME + "\r\n").encode("ascii")


def receipt_blob(record, filename=gate.RECEIPT_NAME):
    memory = io.BytesIO()
    with zipfile.ZipFile(memory, "w") as archive:
        archive.writestr(filename, json.dumps(record))
    return memory.getvalue()


def fixture():
    repo = {"full_name": gate.REPO}
    event = {"pull_request": {
        "head": {"repo": repo.copy(), "ref": "DEV", "sha": HEAD},
        "base": {"repo": repo.copy(), "ref": "main", "sha": BASE},
    }}

    def job(name, steps):
        return {"name": name, "run_attempt": ATTEMPT, "conclusion": "success",
                "steps": [{"name": s, "conclusion": "success"} for s in sorted(steps)]}

    record = gate.receipt_identity(HEAD, RUN, ATTEMPT, TAG)
    record.update(zip_size=len(PACKAGE), zip_digest=gate.sha256(PACKAGE),
                  sums_size=len(SUMS), sums_digest=gate.sha256(SUMS))
    archive = receipt_blob(record)
    answers = {
        "/actions/workflows/windows.yml": {"id": WORKFLOW_ID, "path": gate.WORKFLOW},
        f"/actions/workflows/{WORKFLOW_ID}/runs": {"workflow_runs": [{
            "id": RUN, "workflow_id": WORKFLOW_ID, "path": gate.WORKFLOW,
            "head_branch": "DEV", "event": "push", "head_sha": HEAD,
            "head_repository": repo.copy(), "status": "completed", "conclusion": "success",
            "run_number": 31, "run_attempt": ATTEMPT,
        }]},
        f"/actions/runs/{RUN}/attempts/{ATTEMPT}/jobs": {"jobs": [
            job("build", gate.BUILD_STEPS), job("publish", gate.PUBLISH_STEPS),
        ]},
        f"/actions/runs/{RUN}/artifacts": {"artifacts": [{
            "id": 71, "name": f"BeyGram-DEV-promotion-{RUN}-{ATTEMPT}-{HEAD}",
            "size_in_bytes": len(archive), "digest": gate.sha256(archive), "expired": False,
            "workflow_run": {"id": RUN, "head_sha": HEAD, "head_branch": "DEV"},
        }]},
        f"/git/ref/tags/{TAG}": {"ref": f"refs/tags/{TAG}", "object": {"type": "commit", "sha": HEAD}},
        f"/releases/tags/{TAG}": {
            "tag_name": TAG, "draft": False, "prerelease": True,
            "assets": [
                {"id": ident, "name": name, "state": "uploaded", "size": len(body),
                 "digest": gate.sha256(body)}
                for ident, name, body in ((72, gate.ZIP_NAME, PACKAGE), (73, gate.SUMS_NAME, SUMS))
            ],
        },
    }

    def get(path, missing_ok=False):
        clean = path.split("?", 1)[0]
        if missing_ok:
            return answers.get(clean)
        return answers[clean]

    binaries = {"/actions/artifacts/71/zip": archive, "/releases/assets/73": SUMS}

    def download(path, limit):
        result = binaries[path]
        assert len(result) <= limit
        return result

    return event, answers, get, download, binaries


class DevPromotionTest(unittest.TestCase):
    def test_exact_merge_and_proven_release_pass(self):
        event, _, get, download, _ = fixture()
        self.assertEqual(gate.verify_merge(event, MERGE, [BASE, HEAD], TREE, TREE), HEAD)
        self.assertEqual(gate.verify_build(get, download, HEAD), (RUN, TAG))

    def test_ref_parent_tree_and_repository_must_match(self):
        event, _, _, _, _ = fixture()
        with self.assertRaises(gate.EvidenceError):
            gate.verify_merge(event, MERGE, [HEAD, BASE], TREE, TREE)
        with self.assertRaises(gate.EvidenceError):
            gate.verify_merge(event, MERGE, [BASE, HEAD], TREE, "d" * 40)
        event["pull_request"]["head"]["repo"]["full_name"] = "elsewhere/BeyGram-Windows"
        with self.assertRaises(gate.EvidenceError):
            gate.verify_merge(event, MERGE, [BASE, HEAD], TREE, TREE)

    def test_other_sha_workflow_branch_event_and_unsuccessful_run_rejected(self):
        for key, value in (("head_sha", BASE), ("workflow_id", -1), ("head_branch", "main"),
                           ("event", "pull_request"), ("conclusion", "failure")):
            with self.subTest(key=key):
                _, evidence, get, download, _ = fixture()
                evidence[f"/actions/workflows/{WORKFLOW_ID}/runs"]["workflow_runs"][0][key] = value
                with self.assertRaises(gate.EvidenceError):
                    gate.verify_build(get, download, HEAD)

    def test_previous_attempt_skipped_or_absent_steps_rejected(self):
        _, evidence, get, download, _ = fixture()
        jobs = evidence[f"/actions/runs/{RUN}/attempts/{ATTEMPT}/jobs"]["jobs"]
        jobs[0]["run_attempt"] -= 1
        with self.assertRaises(gate.EvidenceError):
            gate.verify_build(get, download, HEAD)
        jobs[0]["run_attempt"] = ATTEMPT
        jobs[0]["steps"][1]["conclusion"] = "skipped"
        with self.assertRaises(gate.EvidenceError):
            gate.verify_build(get, download, HEAD)

    def test_dangling_tag_wrong_digest_and_draft_rejected(self):
        for mode in ("tag", "asset", "draft", "release absent"):
            with self.subTest(mode=mode):
                _, evidence, get, download, _ = fixture()
                if mode == "tag":
                    evidence[f"/git/ref/tags/{TAG}"]["object"]["sha"] = BASE
                elif mode == "asset":
                    evidence[f"/releases/tags/{TAG}"]["assets"][0]["digest"] = None
                elif mode == "draft":
                    evidence[f"/releases/tags/{TAG}"]["draft"] = True
                else:
                    evidence.pop(f"/releases/tags/{TAG}")
                with self.assertRaises(gate.EvidenceError):
                    gate.verify_build(get, download, HEAD)

    def test_substituted_well_formed_zip_and_sums_do_not_match_the_build(self):
        _, answers, get, download, binaries = fixture()
        assets = answers[f"/releases/tags/{TAG}"]["assets"]
        replacement = b"x" * len(PACKAGE)
        replacement_sums = (gate.sha256(replacement)[7:] + "  " + gate.ZIP_NAME + "\r\n").encode("ascii")
        assets[0]["digest"] = gate.sha256(replacement)
        assets[1]["digest"] = gate.sha256(replacement_sums)
        binaries["/releases/assets/73"] = replacement_sums
        with self.assertRaises(gate.EvidenceError):
            gate.verify_build(get, download, HEAD)

    def test_sums_integrity_and_zip_size_must_match(self):
        for mode in ("different downloaded sums", "different reported zip size", "duplicate ZIP"):
            with self.subTest(mode=mode):
                _, answers, get, download, binaries = fixture()
                assets = answers[f"/releases/tags/{TAG}"]["assets"]
                if mode == "different downloaded sums":
                    binaries["/releases/assets/73"] = SUMS.replace(SUMS[:1], b"z", 1)
                elif mode == "different reported zip size":
                    assets[0]["size"] += 1
                else:
                    assets.append(assets[0].copy())
                with self.assertRaises(gate.EvidenceError):
                    gate.verify_build(get, download, HEAD)

    def test_wrong_attempt_untrusted_archive_digest_and_no_receipt_fail(self):
        for mode in ("attempt", "digest", "missing", "extra path"):
            with self.subTest(mode=mode):
                _, answers, get, download, binaries = fixture()
                artifacts = answers[f"/actions/runs/{RUN}/artifacts"]["artifacts"]
                def replace_receipt(archive):
                    binaries["/actions/artifacts/71/zip"] = archive
                    artifacts[0].update(digest=gate.sha256(archive), size_in_bytes=len(archive))
                if mode == "attempt":
                    receipt = gate.receipt_identity(HEAD, RUN, ATTEMPT - 1, TAG)
                    receipt.update(zip_size=len(PACKAGE), zip_digest=gate.sha256(PACKAGE),
                                   sums_size=len(SUMS), sums_digest=gate.sha256(SUMS))
                    replace_receipt(receipt_blob(receipt))
                elif mode == "digest":
                    artifacts[0]["digest"] = "sha256:" + "0" * 64
                elif mode == "missing":
                    artifacts.clear()
                else:
                    replace_receipt(receipt_blob({}, "../" + gate.RECEIPT_NAME))
                with self.assertRaises(gate.EvidenceError):
                    gate.verify_build(get, download, HEAD)

    def test_write_receipt_rehashes_actual_package_after_successful_smoke(self):
        class FixturePath:
            def __init__(self, name, body=b""):
                self.name = name
                self.body = body
            def open(self, mode):
                assert mode == "rb"
                return io.BytesIO(self.body)
            def write_text(self, text, encoding):
                self.body = text.encode(encoding)

        env = {
            "GITHUB_SHA": HEAD, "GITHUB_EVENT_NAME": "push",
            "GITHUB_REPOSITORY": gate.REPO, "GITHUB_REF": "refs/heads/DEV",
            "GITHUB_WORKFLOW_REF": f"{gate.REPO}/{gate.WORKFLOW}@refs/heads/DEV",
            "GITHUB_RUN_ID": str(RUN), "GITHUB_RUN_ATTEMPT": str(ATTEMPT), "GITHUB_RUN_NUMBER": "31",
        }
        package = FixturePath(gate.ZIP_NAME, PACKAGE)
        sums = FixturePath(gate.SUMS_NAME, SUMS)
        out = FixturePath(gate.RECEIPT_NAME)
        with patch.object(gate, "git", return_value=HEAD):
            gate.write_receipt(package, sums, out, env)
            report = json.loads(out.body)
            self.assertEqual(report["zip_digest"], gate.sha256(PACKAGE))
            self.assertEqual(report["sums_digest"], gate.sha256(SUMS))
            package.body = b"modified after checksum"
            with self.assertRaises(gate.EvidenceError):
                gate.write_receipt(package, sums, out, env)
            env["GITHUB_EVENT_NAME"] = "pull_request"
            with self.assertRaises(gate.EvidenceError):
                gate.write_receipt(package, sums, out, env)

    def test_redirect_is_credential_free_and_rejects_wrong_host(self):
        valid_url = "https://fixture.blob.core.windows.net/example?synthetic=1"
        redirects = ((valid_url, True), ("http://fixture.blob.core.windows.net/x", False),
                     ("https://release-assets.githubusercontent.com.invalid.test/x", False),
                     ("https://someone@release-assets.githubusercontent.com/x", False))
        for url, acceptable in redirects:
            with self.subTest(url=url):
                with patch.object(gate.urllib.request, "build_opener") as create:
                    opener = create.return_value
                    def open_request(request, timeout):
                        if request.full_url.startswith("https://api.github.com/"):
                            self.assertEqual(request.get_header("Authorization"), "Bearer dummy")
                            raise urllib.error.HTTPError(request.full_url, 302, "", {"Location": url}, None)
                        self.assertEqual(request.full_url, valid_url)
                        self.assertIsNone(request.get_header("Authorization"))
                        return io.BytesIO(SUMS)
                    opener.open.side_effect = open_request
                    download = gate.github_download("dummy")
                    if acceptable:
                        self.assertEqual(download("/releases/assets/73", gate.SUMS_LIMIT), SUMS)
                        self.assertEqual(opener.open.call_count, 2)
                    else:
                        with self.assertRaises(gate.EvidenceError):
                            download("/releases/assets/73", gate.SUMS_LIMIT)
                        self.assertEqual(opener.open.call_count, 1)
