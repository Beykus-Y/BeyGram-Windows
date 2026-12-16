"""Read-only DEV -> main evidence gate; never builds or publishes a package."""
import hashlib
import io
import json
import os
import re
import subprocess
import sys
import zipfile
from pathlib import Path
import urllib.error
import urllib.parse
import urllib.request

REPO = "Beykus-Y/BeyGram-Windows"
SHA = re.compile(r"[0-9a-f]{40}\Z")
DIGEST = re.compile(r"sha256:[0-9a-f]{64}\Z")
WORKFLOW = ".github/workflows/windows.yml"
ZIP_NAME = "BeyGram-win64-portable.zip"
SUMS_NAME = "SHA256SUMS.txt"
RECEIPT_NAME = "promotion-receipt.json"
RECEIPT_LIMIT = 2048
ARCHIVE_LIMIT = 8192
SUMS_LIMIT = 256
SUM_LINE = re.compile(rb"([0-9a-f]{64})  BeyGram-win64-portable\.zip\r?\n\Z")
BUILD_STEPS = {
    "Build and package Windows x64",
    "Verify package and cold start with a fresh profile",
    "Upload the verified package",
    "Upload the exact promotion receipt",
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


def receipt_identity(head_sha, run_id, attempt, tag):
    return {"schema": 1, "repo": REPO, "workflow": WORKFLOW, "sha": head_sha,
            "run_id": run_id, "run_attempt": attempt, "tag": tag}


def read_limited(file, limit):
    body = file.read(limit + 1)
    require(len(body) <= limit, "Promotion evidence exceeded the allowed size.")
    return body


def write_receipt(zip_path, sums_path, out, env):
    head = env.get("GITHUB_SHA")
    require(env.get("GITHUB_EVENT_NAME") == "workflow_dispatch"
            and env.get("GITHUB_REPOSITORY") == REPO
            and env.get("GITHUB_REF") == "refs/heads/DEV"
            and env.get("GITHUB_WORKFLOW_REF") == f"{REPO}/{WORKFLOW}@refs/heads/DEV"
            and SHA.fullmatch(head or "") and git("rev-parse", "HEAD") == head,
            "Only the trusted exact DEV package build can write the promotion receipt.")
    numbers = [env.get(key, "") for key in ("GITHUB_RUN_ID", "GITHUB_RUN_ATTEMPT", "GITHUB_RUN_NUMBER")]
    require(all(re.fullmatch(r"[1-9]\d{0,14}", value) for value in numbers),
            "Invalid DEV run identity.")
    run, attempt, number = map(int, numbers)
    require(zip_path.name == ZIP_NAME and sums_path.name == SUMS_NAME and out.name == RECEIPT_NAME,
            "Unexpected DEV input or receipt filenames.")
    with sums_path.open("rb") as file:
        sums = read_limited(file, SUMS_LIMIT)
    line = SUM_LINE.fullmatch(sums)
    require(line is not None, "DEV SHA256SUMS is not the expected single ZIP line.")
    hash_object = hashlib.sha256()
    size = 0
    with zip_path.open("rb") as file:
        for chunk in iter(lambda: file.read(1024 * 1024), b""):
            hash_object.update(chunk)
            size += len(chunk)
    digest = hash_object.hexdigest()
    require(digest == line[1].decode("ascii"), "DEV ZIP does not match the build's checksums.")
    require(size > 0, "DEV ZIP is empty.")
    report = receipt_identity(head, run, attempt, f"desktop-dev-{number}")
    report.update(zip_size=size, zip_digest=f"sha256:{digest}", sums_size=len(sums),
                  sums_digest="sha256:" + hashlib.sha256(sums).hexdigest())
    out.write_text(json.dumps(report, sort_keys=True) + "\n", encoding="utf-8")


def sha256(body):
    return "sha256:" + hashlib.sha256(body).hexdigest()


def read_receipt(archive, expected):
    try:
        with zipfile.ZipFile(io.BytesIO(archive)) as bundle:
            entries = bundle.infolist()
            if len(entries) != 1:
                return None
            member = entries[0]
            if member.filename != RECEIPT_NAME or member.file_size > RECEIPT_LIMIT:
                return None
            with bundle.open(member) as file:
                record = json.loads(read_limited(file, RECEIPT_LIMIT))
    except (ValueError, KeyError, RuntimeError, OSError, zipfile.BadZipFile):
        return None
    if not isinstance(record, dict) or set(record) != set(expected) | {
        "zip_size", "zip_digest", "sums_size", "sums_digest"
    }:
        return None
    for name, value in expected.items():
        if type(record[name]) is not type(value) or record[name] != value:
            return None
    if not (type(record["zip_size"]) is int and record["zip_size"] > 0
            and type(record["sums_size"]) is int and 0 < record["sums_size"] <= SUMS_LIMIT
            and all(isinstance(record[k], str) and DIGEST.fullmatch(record[k])
                    for k in ("zip_digest", "sums_digest"))):
        return None
    return record


def compare_release_assets(assets, record, download):
    def asset(name):
        matches = [item for item in assets if item.get("name") == name]
        return matches[0] if len(matches) == 1 and published_asset_shape(matches[0]) else None

    zip_asset, sums_asset = asset(ZIP_NAME), asset(SUMS_NAME)
    if not zip_asset or not sums_asset:
        return False
    if (zip_asset["digest"] != record["zip_digest"] or zip_asset["size"] != record["zip_size"]
            or sums_asset["digest"] != record["sums_digest"]
            or sums_asset["size"] != record["sums_size"]):
        return False
    sums_id = sums_asset.get("id")
    if type(sums_id) is not int or sums_id <= 0:
        return False
    sums = download(f"/releases/assets/{sums_id}", SUMS_LIMIT)
    if len(sums) != record["sums_size"] or sha256(sums) != record["sums_digest"]:
        return False
    line = SUM_LINE.fullmatch(sums)
    return line is not None and "sha256:" + line[1].decode("ascii") == record["zip_digest"]


def get_receipt(get, download, *, head_sha, run_id, attempt, tag):
    name = f"BeyGram-DEV-promotion-{run_id}-{attempt}-{head_sha}"
    query = urllib.parse.urlencode({"name": name, "per_page": 10})
    artifacts = get(f"/actions/runs/{run_id}/artifacts?{query}")["artifacts"]
    matches = [artifact for artifact in artifacts if artifact.get("name") == name]
    if len(matches) != 1:
        return None
    metadata = matches[0]
    run = metadata.get("workflow_run") or {}
    artifact_id, size, digest = (metadata.get(k) for k in ("id", "size_in_bytes", "digest"))
    if not (metadata.get("expired") is False
            and type(artifact_id) is int and artifact_id > 0
            and type(size) is int and 0 < size <= ARCHIVE_LIMIT
            and isinstance(digest, str) and DIGEST.fullmatch(digest)
            and run.get("id") == run_id and run.get("head_sha") == head_sha
            and run.get("head_branch") == "DEV"):
        return None
    archive = download(f"/actions/artifacts/{artifact_id}/zip", ARCHIVE_LIMIT)
    if len(archive) != size or sha256(archive) != digest:
        return None
    return read_receipt(archive, receipt_identity(head_sha, run_id, attempt, tag))


def verify_build(get, download, head_sha):
    workflow = get("/actions/workflows/windows.yml")
    workflow_id = workflow.get("id")
    require(type(workflow_id) is int and workflow_id > 0 and workflow.get("path") == WORKFLOW,
            "The trusted Windows workflow is unavailable.")
    query = urllib.parse.urlencode({"branch": "DEV", "event": "workflow_dispatch",
                                    "head_sha": head_sha, "status": "success",
                                    "per_page": 20})
    runs = get(f"/actions/workflows/{workflow_id}/runs?{query}")["workflow_runs"]
    for run in runs:
        if not (run.get("workflow_id") == workflow_id and run.get("path") == WORKFLOW
                and run.get("head_branch") == "DEV" and run.get("event") == "workflow_dispatch"
                and run.get("head_sha") == head_sha and run.get("status") == "completed"
                and run.get("conclusion") == "success"
                and (run.get("head_repository") or {}).get("full_name") == REPO):
            continue
        run_id, attempt, number = (run.get(k) for k in ("id", "run_attempt", "run_number"))
        if any(type(n) is not int or n <= 0 for n in (run_id, attempt, number)):
            continue
        jobs = get(f"/actions/runs/{run_id}/attempts/{attempt}/jobs?per_page=50")["jobs"]
        if not successful_job(jobs, "build", BUILD_STEPS, attempt):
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
        record = get_receipt(get, download, head_sha=head_sha, run_id=run_id,
                             attempt=attempt, tag=tag_name)
        if record and compare_release_assets(release.get("assets", []), record, download):
            return run_id, tag_name
    raise EvidenceError("No matching trusted DEV manual build with successful Windows package, cold-start, build receipt and release proof.")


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


def trusted_delivery_url(location):
    try:
        url = urllib.parse.urlsplit(location)
        host = url.hostname or ""
        return (url.scheme == "https" and url.port in (None, 443)
                and url.username is None and url.password is None and not url.fragment
                and (host in ("release-assets.githubusercontent.com", "objects.githubusercontent.com")
                     or host.endswith(".actions.githubusercontent.com")
                     or host.endswith(".blob.core.windows.net")))
    except (ValueError, TypeError):
        return False


def github_download(token):
    opener = urllib.request.build_opener(NoRedirect)

    def download(path, limit):
        require(bool(re.fullmatch(r"/(?:actions/artifacts/[1-9]\d*/zip|releases/assets/[1-9]\d*)", path)),
                "An unsupported binary evidence endpoint was requested.")
        accept = "application/octet-stream" if path.startswith("/releases/") else "application/vnd.github+json"
        request = urllib.request.Request(
            f"https://api.github.com/repos/{REPO}{path}",
            headers={"Authorization": f"Bearer {token}", "Accept": accept,
                     "X-GitHub-Api-Version": "2022-11-28"},
        )
        try:
            with opener.open(request, timeout=15) as result:
                return read_limited(result, limit)
        except urllib.error.HTTPError as error:
            location = error.headers.get("Location")
            if error.code not in (301, 302, 307, 308) or not trusted_delivery_url(location):
                raise EvidenceError(f"GitHub binary evidence lookup failed (HTTP {error.code}).") from None
            # Never forward the GitHub token to a redirected asset host.
            try:
                with opener.open(urllib.request.Request(location), timeout=15) as result:
                    return read_limited(result, limit)
            except OSError:
                raise EvidenceError("The GitHub evidence download was unavailable.") from None
        except OSError:
            raise EvidenceError("The GitHub evidence download was unavailable.") from None

    return download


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
    run, tag = verify_build(github_api(token), github_download(token), head)
    print(f"DEV promotion evidence: {head}, trusted Windows run {run}, prerelease {tag}.")


if __name__ == "__main__":
    try:
        if len(sys.argv) == 5 and sys.argv[1] == "--write-receipt":
            write_receipt(*(Path(arg) for arg in sys.argv[2:]), os.environ)
        else:
            require(len(sys.argv) == 1, "Unsupported promotion evidence command.")
            main()
    except (EvidenceError, KeyError, TypeError, OSError, ValueError, subprocess.SubprocessError) as error:
        print(str(error) if isinstance(error, EvidenceError) else "DEV promotion evidence could not be verified.")
        raise SystemExit(1) from None
