#!/bin/bash
#
# ci-wait.sh - verify one GitHub Actions run for one commit, under the bounded
# wait rule (.clinerules section 6). One invocation is one bounded check:
#
#   * it counts the check in a per-target counter file **before** the first call,
#     so the cap cannot be skipped by forgetting to count, and it refuses to run
#     once the cap is reached - reporting the state and the log paths instead;
#   * within that one check it waits for the run under its own deadline
#     (CI_WAIT_WAIT), polling internally until the run completes or the deadline
#     passes, then reports once. The deadline ends the loop by construction, so
#     the check cannot spin;
#   * it retries an unobservable API answer **once** (a retry is not a poll and
#     does not consume a second count) and reports a second failure instead of
#     re-issuing it again.
#
# Usage: tests/ci-wait.sh <commit-sha> [target] [workflow-name]
#
# The sha may be abbreviated: it is resolved with `git rev-parse` before the
# call, because the API matches head_sha exactly and a short sha finds nothing.
# The default workflow is "Native regressions"; the default target is that
# workflow with spaces replaced by dashes. A GitHub run counts as verified only
# when the API reports status "completed" and every job's conclusion is
# "success" (rule 6).
#
# Exit codes (tests/README.md conventions):
#   0  the target run is completed and every job succeeded (verified)
#   1  the target run is completed but at least one job did not succeed
#   2  invalid usage
#   3  the poll cap for this target is reached - no check was made
#   4  no run exists for this commit
#   5  the target run is still queued or in progress
#   77 a prerequisite is missing (curl, python3) or the API was unreachable
#
# Environment:
#   CI_WAIT_MAX_CHECKS  checks allowed per target            (default 10)
#   CI_WAIT_WAIT        seconds one check waits for the run  (default 0 = a single
#                       look; set it to wait for a fresh run to finish)
#   CI_WAIT_INTERVAL    seconds between internal polls       (default 60)
#   CI_WAIT_TIMEOUT     seconds allowed per API call         (default 25)
#   CI_WAIT_TOKEN       API token; falls back to GITHUB_TOKEN or GH_TOKEN. An
#                       unauthenticated client is limited to 60 calls per hour,
#                       which a wait can use up, so set a token when you have one.
#   CI_WAIT_REPO        owner/repo     (default: parsed from the origin remote)
#   CI_WAIT_COUNT_DIR   counter and API logs                 (default /tmp)
#   CI_WAIT_API_BASE    API endpoint (default https://api.github.com); set it to
#                       a dead endpoint to exercise the retry path offline

set -u

workflow=Native\ regressions
sha=
target=
max_checks=${CI_WAIT_MAX_CHECKS:-10}
timeout_s=${CI_WAIT_TIMEOUT:-25}
count_dir=${CI_WAIT_COUNT_DIR:-/tmp}
api_base=${CI_WAIT_API_BASE:-https://api.github.com}
wait_s=${CI_WAIT_WAIT:-0}
interval=${CI_WAIT_INTERVAL:-60}
# Unauthenticated API calls are limited to 60 per hour, which a CI wait can use up.
# An authenticated request raises the limit, so use a token when one is available.
token=${CI_WAIT_TOKEN:-${GITHUB_TOKEN:-${GH_TOKEN:-}}}
auth=()
if [[ -n $token ]]; then
    auth=(-H "Authorization: Bearer $token")
fi

usage()
{
    printf 'usage: %s <commit-sha> [target] [workflow-name]\n' "${0##*/}" >&2
    printf '       verifies the GitHub Actions run for a commit, under the poll cap\n' >&2
}

finish()
{
    local code=$1
    shift
    printf 'EXIT: %s %s\n' "$code" "$*"
    exit "$code"
}

die_usage()
{
    printf 'ci-wait: %s\n' "$1" >&2
    usage
    finish 2 "$1"
}

# --- prerequisites -----------------------------------------------------------

for tool in curl python3; do
    if ! command -v "$tool" >/dev/null 2>&1; then
        printf 'ci-wait: %s is required\n' "$tool" >&2
        finish 77 "missing prerequisite $tool"
    fi
done

# --- arguments ---------------------------------------------------------------

if (($# < 1)); then
    die_usage 'a commit sha is required'
fi
sha=$1
shift
if (($# > 0)); then
    target=$1
    shift
fi
if (($# > 0)); then
    workflow=$1
    shift
fi
if (($# > 0)); then
    die_usage 'too many arguments'
fi
if [[ ! $sha =~ ^[0-9a-fA-F]{7,40}$ ]]; then
    die_usage "not a commit sha: $sha"
fi
# The API matches head_sha exactly, so an abbreviated sha finds nothing. Resolve
# it against the local repository first.
resolved=$(git rev-parse --verify --quiet "${sha}^{commit}" 2>/dev/null) || resolved=
if [[ -n $resolved ]]; then
    sha=$resolved
fi
if [[ ! $sha =~ ^[0-9a-fA-F]{40}$ ]]; then
    die_usage "the API needs a full 40-character sha (got '$sha')"
fi
if [[ -z $target ]]; then
    target=${workflow// /-}
fi
if [[ ! $target =~ ^[A-Za-z0-9._-]+$ ]]; then
    die_usage "not a usable target name: $target"
fi
if [[ ! $max_checks =~ ^[0-9]+$ ]] || ((max_checks < 1)); then
    die_usage 'CI_WAIT_MAX_CHECKS must be a positive integer'
fi
if [[ ! $wait_s =~ ^[0-9]+$ ]]; then
    die_usage 'CI_WAIT_WAIT must be a non-negative integer'
fi
if [[ ! $interval =~ ^[1-9][0-9]*$ ]]; then
    die_usage 'CI_WAIT_INTERVAL must be a positive integer'
fi

repo=${CI_WAIT_REPO:-}
if [[ -z $repo ]]; then
    url=$(git remote get-url origin 2>/dev/null) || url=
    repo=${url#https://github.com/}
    repo=${repo#git@github.com:}
    repo=${repo%.git}
fi
if [[ ! $repo =~ ^[A-Za-z0-9._-]+/[A-Za-z0-9._-]+$ ]]; then
    die_usage "cannot determine owner/repo, set CI_WAIT_REPO (got '$repo')"
fi

if ! mkdir -p "$count_dir" 2>/dev/null; then
    die_usage "cannot write $count_dir"
fi

# --- the poll cap (rule 6) ---------------------------------------------------
#
# The count is incremented before the API call, so a check that dies half way
# still counts. The cap therefore cannot be bypassed by not counting.

count_file=$count_dir/poll-$target.count
count=$(cat "$count_file" 2>/dev/null) || count=0
if [[ ! $count =~ ^[0-9]+$ ]]; then
    count=0
fi
if ((count >= max_checks)); then
    printf 'ci-wait: poll cap reached for %s: %d of %d checks used\n' \
        "$target" "$count" "$max_checks" >&2
    printf 'ci-wait: stop and report this state; do not check again\n' >&2
    printf 'ci-wait: counter %s; API logs %s\n' "$count_file" \
        "$count_dir/ci-wait-$target-*.json" >&2
    finish 3 "cap reached ($count/$max_checks) for $target"
fi
count=$((count + 1))
if ! printf '%s\n' "$count" > "$count_file"; then
    finish 77 "cannot write the counter $count_file"
fi

printf 'check %d of %d for %s (%s at %s)\n' \
    "$count" "$max_checks" "$target" "$sha" "$repo"

# --- one bounded wait with its own deadline (rule 6) -------------------------
#
# One invocation is one check, and one check is one bounded wait: the script
# polls internally until the run completes or the deadline set by CI_WAIT_WAIT
# passes, then reports once. The deadline is what makes it safe - the loop ends
# by construction, so it cannot spin. An unobservable API answer is retried once
# and is not a poll for a changed target, so it does not consume a second count.

runs_log=$count_dir/ci-wait-$target-$count-runs.json
runs_err=$runs_log.err
deadline=$((SECONDS + wait_s))

# fetch_runs: one API call, retried once only when the result is unobservable.
# Sets runs_parsed; reports and exits when the response cannot be used.
fetch_runs()
{
    local attempt=0
    while :; do
        attempt=$((attempt + 1))
        : > "$runs_log"
        if timeout "$timeout_s" curl -sS "${auth[@]+"${auth[@]}"}" -o "$runs_log" \
                "$api_base/repos/$repo/actions/runs?head_sha=$sha&per_page=20" \
                2>"$runs_err" && [[ -s $runs_log ]]; then
            break
        fi
        if ((attempt >= 2)); then
            printf 'ci-wait: the API did not answer after %d attempts\n' "$attempt" >&2
            printf 'ci-wait: response %s; error log %s\n' "$runs_log" "$runs_err" >&2
            finish 77 "API unreachable for $sha (log $runs_log)"
        fi
        printf 'ci-wait: no observable result, retrying once\n' >&2
        sleep 2
    done

    runs_parsed=$(python3 - "$workflow" "$runs_log" <<'PY'
import json, sys
workflow, path = sys.argv[1], sys.argv[2]
try:
    doc = json.load(open(path))
except Exception as exc:                       # unreadable or not JSON
    print('PARSE|%s' % exc)
    raise SystemExit(0)
if 'workflow_runs' not in doc:                 # rate limit, 404, auth
    print('APIERR|%s' % doc.get('message', 'no workflow_runs in the response'))
    raise SystemExit(0)
for run in doc['workflow_runs']:
    if workflow and run.get('name') != workflow:
        continue
    print('RUN|%s|%s|%s|%s|%s' % (run.get('run_number'), run.get('name'),
                                  run.get('status'), run.get('conclusion'),
                                  run.get('id')))
PY
)

    case $runs_parsed in
        PARSE\|*)  finish 77 "cannot parse the API response (log $runs_log)";;
        APIERR\|*) finish 77 "the API refused the request: ${runs_parsed#APIERR|} (set CI_WAIT_TOKEN or GITHUB_TOKEN to raise the rate limit)";;
    esac
}

while :; do
    fetch_runs
    if [[ -n $runs_parsed ]]; then
        first_run=${runs_parsed%%$'\n'*}
        IFS='|' read -r _ run_no run_name status conclusion run_id <<<"$first_run"
        printf 'run %s "%s": status %s, conclusion %s\n' \
            "$run_no" "$run_name" "$status" "${conclusion:-none}"
        if [[ $status == completed ]]; then
            break
        fi
        if ((SECONDS >= deadline)); then
            printf 'ci-wait: the run is still %s, so it is not verified\n' "$status" >&2
            finish 5 "$run_name run $run_no is $status"
        fi
        printf 'ci-wait: still %s; this check waits up to %d s in total\n' \
            "$status" "$wait_s" >&2
    else
        if ((SECONDS >= deadline)); then
            printf 'ci-wait: no "%s" run exists for %s\n' "$workflow" "$sha" >&2
            printf 'ci-wait: response %s\n' "$runs_log" >&2
            finish 4 "no $workflow run for $sha"
        fi
        printf 'ci-wait: no "%s" run for %s yet; waiting\n' "$workflow" "$sha" >&2
    fi
    sleep "$interval"
done

# --- the job conclusions decide whether the run is verified (rule 6) ---------

jobs_log=$count_dir/ci-wait-$target-$count-jobs.json
if ! timeout "$timeout_s" curl -sS "${auth[@]+"${auth[@]}"}" -o "$jobs_log" \
        "$api_base/repos/$repo/actions/runs/$run_id/jobs" \
        2>"$jobs_log.err" || [[ ! -s $jobs_log ]]; then
    printf 'ci-wait: the run is completed but its job list is unobservable\n' >&2
    printf 'ci-wait: response %s; error log %s\n' "$jobs_log" "$jobs_log.err" >&2
    finish 77 "job list unavailable for run $run_no (log $jobs_log)"
fi

jobs_parsed=$(python3 - "$jobs_log" <<'PY'
import json, sys
doc = json.load(open(sys.argv[1]))
for job in doc.get('jobs', []):
    print('%s|%s|%s' % (job.get('name'), job.get('status'),
                        job.get('conclusion')))
PY
)

bad=
while IFS='|' read -r job job_status job_conclusion; do
    [[ -z $job ]] && continue
    printf 'job "%s": %s/%s\n' "$job" "$job_status" "${job_conclusion:-none}"
    if [[ $job_status != completed || $job_conclusion != success ]]; then
        bad=${bad:+$bad, }"$job"
    fi
done <<<"$jobs_parsed"

if [[ -n $bad ]]; then
    finish 1 "run $run_no did not succeed: $bad"
fi
finish 0 "run $run_no \"$run_name\" completed, every job success"
