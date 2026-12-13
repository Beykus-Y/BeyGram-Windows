"""Read-only DEV -> main evidence gate; never builds or publishes a package."""
import json
import os
import re
import subprocess
import urllib.error
import urllib.parse
import urllib.request

REPO = "Beykus-Y/BeyGram-Windows"
SHA = re.compile(r"[0-9a-f]{40}\Z")
DIGEST = re.compile(r"sha256:[0-9a-f]{64}\Z")
WORKFLOW = ".github/workflows/windows.yml"
BUILD_STEPS = {
    "Build and package Windows x64",
    "Verify package and cold start with a fresh profile",
    "Upload the verified package",
}
PUBLISH_STEPS = {"Verify the transferred package and prepare release metadata", "Publish immutable DEV prerelease"}


class EvidenceError(Exception):
    pass


class NoRedirect(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, *args, **kwargs):
        return None


def require(condition, reason):
    if not condition:
        raise EvidenceError(reason)


def verify_merge(event, merge_sha, parents, head_tree, merge_tree):
    pr = event["pull_request"]
    head = pr["head"]
    base = pr["base"]
    require(head["repo"]["full_name"] == REPO == base["repo"]["full_name"]
            and head["ref"] == "DEV" and base["ref"] == "main",
            "Promotion requires a same-repository DEV -> main PR.")
    require(all(SHA.fullmatch(value or "") for value in
                (head["sha"], base["sha"], merge_sha, head_tree, merge_tree)),
            "A complete source, base, and merge identity is required.")
    require(parents == [base["sha"], head["sha"]],
            "The tested checkout is not this PR's exact GitHub merge.")
    require(head_tree == merge_tree, "The proposed merge tree differs from the DEV build tree.")
    return head["sha"]


def successful_job(jobs, name, steps, attempt):
    matching = [job for job in jobs if job.get("name") == name]
    if len(matching) != 1:
        return False
    job = matching[0]
    return (job.get("conclusion") == "success"
            and job.get("run_attempt") == attempt
            and steps <= {s["name"] for s in job.get("steps", [])
                           if s.get("conclusion") == "success"})


def published_asset_shape(asset):
    return (asset.get("state") == "uploaded"
            and type(asset.get("size")) is int and asset["size"] > 0
            and bool(DIGEST.fullmatch(asset.get("digest") or "")))


def verify_build(get, head_sha):
    workflow = get("/actions/workflows/windows.yml")
    workflow_id = workflow.get("id")
    require(type(workflow_id) is int and workflow_id > 0 and workflow.get("path") == WORKFLOW,
            "The trusted Windows workflow is unavailable.")
    query = urllib.parse.urlencode({"branch": "DEV", "event": "push", "head_sha": head_sha,
                                    "status": "success", "per_page": 20})
    runs = get(f"/actions/workflows/{workflow_id}/runs?{query}")["workflow_runs"]
    for run in runs:
        if not (run.get("workflow_id") == workflow_id and run.get("path") == WORKFLOW
                and run.get("head_branch") == "DEV" and run.get("event") == "push"
                and run.get("head_sha") == head_sha and run.get("status") == "completed"
                and run.get("conclusion") == "success"
                and (run.get("head_repository") or {}).get("full_name") == REPO):
            continue
        run_id, attempt, number = (run.get(k) for k in ("id", "run_attempt", "run_number"))
        if any(type(n) is not int or n <= 0 for n in (run_id, attempt, number)):
            continue
        jobs = get(f"/actions/runs/{run_id}/attempts/{attempt}/jobs?per_page=50")["jobs"]
        if not (successful_job(jobs, "build", BUILD_STEPS, attempt)
                and successful_job(jobs, "publish", PUBLISH_STEPS, attempt)):
            continue
        tag_name = f"desktop-dev-{number}"
        tag = get(f"/git/ref/tags/{tag_name}", missing_ok=True)
        if not tag or tag.get("ref") != f"refs/tags/{tag_name}":
            continue
        target = tag.get("object", {})
        # gh release create --target normally produces a lightweight tag.
        for _ in range(3):
            if target.get("type") != "tag":
                break
            tagged_sha = target.get("sha")
            if not SHA.fullmatch(tagged_sha or ""):
                break
            target = get(f"/git/tags/{tagged_sha}").get("object", {})
        if target.get("type") != "commit" or target.get("sha") != head_sha:
            continue
        release = get(f"/releases/tags/{tag_name}", missing_ok=True)
        if not release or release.get("tag_name") != tag_name or release.get("draft") is not False \
                or release.get("prerelease") is not True:
            continue
        assets = release.get("assets", [])
        for name in ("BeyGram-win64-portable.zip", "SHA256SUMS.txt"):
            matches = [a for a in assets if a.get("name") == name and published_asset_shape(a)]
            if len(matches) != 1:
                break
        else:
            return run_id, tag_name
    raise EvidenceError("No matching trusted DEV push with successful Windows package, cold-start and release proof.")


def github_api(token):
    opener = urllib.request.build_opener(NoRedirect)

    def get(path, missing_ok=False):
        request = urllib.request.Request(
            f"https://api.github.com/repos/{REPO}{path}",
            headers={"Authorization": f"Bearer {token}",
                     "Accept": "application/vnd.github+json",
                     "X-GitHub-Api-Version": "2022-11-28"},
        )
        try:
            with opener.open(request, timeout=15) as result:
                return json.load(result)
        except urllib.error.HTTPError as error:
            if missing_ok and error.code == 404:
                return None
            raise EvidenceError(f"GitHub evidence lookup failed (HTTP {error.code}).") from None
        except (OSError, ValueError):
            raise EvidenceError("GitHub evidence lookup was not readable.") from None

    return get


def git(*args):
    return subprocess.check_output(["git", *args], text=True, timeout=15).strip()


def main():
    require(os.environ.get("GITHUB_EVENT_NAME") == "pull_request"
            and os.environ.get("GITHUB_REPOSITORY") == REPO,
            "This gate is for the canonical repository's PR event.")
    with open(os.environ["GITHUB_EVENT_PATH"], encoding="utf-8") as file:
        event = json.load(file)
    commit, *parents = git("rev-list", "--parents", "-n", "1", "HEAD").split()
    require(commit == os.environ.get("GITHUB_SHA"), "Unexpected checkout SHA.")
    expected = event["pull_request"]["head"]["sha"]
    require(bool(SHA.fullmatch(expected)), "Invalid DEV head identity.")
    head = verify_merge(event, commit, parents, git("rev-parse", expected + "^{tree}"),
                        git("rev-parse", "HEAD^{tree}"))
    token = os.environ.get("GH_TOKEN")
    require(bool(token), "GitHub API evidence token is missing.")
    run, tag = verify_build(github_api(token), head)
    print(f"DEV promotion evidence: {head}, trusted Windows run {run}, prerelease {tag}.")


if __name__ == "__main__":
    try:
        main()
    except (EvidenceError, KeyError, TypeError, OSError, ValueError, subprocess.SubprocessError) as error:
        print(str(error) if isinstance(error, EvidenceError) else "DEV promotion evidence could not be verified.")
        raise SystemExit(1) from None
