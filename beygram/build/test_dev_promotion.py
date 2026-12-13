import importlib.util
import pathlib
import unittest

SOURCE = pathlib.Path(__file__).with_name("verify-dev-promotion.py")
SPEC = importlib.util.spec_from_file_location("verify_dev_promotion", SOURCE)
gate = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(gate)

HEAD, BASE, MERGE, TREE = (letter * 40 for letter in "abce")
RUN = 100
ATTEMPT = 2
WORKFLOW_ID = 52
TAG = "desktop-dev-31"


def fixture():
    repo = {"full_name": gate.REPO}
    event = {"pull_request": {
        "head": {"repo": repo.copy(), "ref": "DEV", "sha": HEAD},
        "base": {"repo": repo.copy(), "ref": "main", "sha": BASE},
    }}

    def job(name, steps):
        return {"name": name, "run_attempt": ATTEMPT, "conclusion": "success",
                "steps": [{"name": s, "conclusion": "success"} for s in sorted(steps)]}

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
        f"/git/ref/tags/{TAG}": {"ref": f"refs/tags/{TAG}", "object": {"type": "commit", "sha": HEAD}},
        f"/releases/tags/{TAG}": {
            "tag_name": TAG, "draft": False, "prerelease": True,
            "assets": [{
                "name": name, "state": "uploaded", "size": 20, "digest": "sha256:" + "f" * 64,
            } for name in ("BeyGram-win64-portable.zip", "SHA256SUMS.txt")],
        },
    }

    def get(path, missing_ok=False):
        clean = path.split("?", 1)[0]
        if missing_ok:
            return answers.get(clean)
        return answers[clean]

    return event, answers, get


class DevPromotionTest(unittest.TestCase):
    def test_exact_merge_and_proven_release_pass(self):
        event, _, get = fixture()
        self.assertEqual(gate.verify_merge(event, MERGE, [BASE, HEAD], TREE, TREE), HEAD)
        self.assertEqual(gate.verify_build(get, HEAD), (RUN, TAG))

    def test_ref_parent_tree_and_repository_must_match(self):
        event, _, _ = fixture()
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
                _, evidence, get = fixture()
                evidence[f"/actions/workflows/{WORKFLOW_ID}/runs"]["workflow_runs"][0][key] = value
                with self.assertRaises(gate.EvidenceError):
                    gate.verify_build(get, HEAD)

    def test_previous_attempt_skipped_or_absent_steps_rejected(self):
        _, evidence, get = fixture()
        jobs = evidence[f"/actions/runs/{RUN}/attempts/{ATTEMPT}/jobs"]["jobs"]
        jobs[0]["run_attempt"] -= 1
        with self.assertRaises(gate.EvidenceError):
            gate.verify_build(get, HEAD)
        jobs[0]["run_attempt"] = ATTEMPT
        jobs[0]["steps"][1]["conclusion"] = "skipped"
        with self.assertRaises(gate.EvidenceError):
            gate.verify_build(get, HEAD)

    def test_dangling_tag_wrong_digest_and_draft_rejected(self):
        for mode in ("tag", "asset", "draft", "release absent"):
            with self.subTest(mode=mode):
                _, evidence, get = fixture()
                if mode == "tag":
                    evidence[f"/git/ref/tags/{TAG}"]["object"]["sha"] = BASE
                elif mode == "asset":
                    evidence[f"/releases/tags/{TAG}"]["assets"][0]["digest"] = None
                elif mode == "draft":
                    evidence[f"/releases/tags/{TAG}"]["draft"] = True
                else:
                    evidence.pop(f"/releases/tags/{TAG}")
                with self.assertRaises(gate.EvidenceError):
                    gate.verify_build(get, HEAD)
