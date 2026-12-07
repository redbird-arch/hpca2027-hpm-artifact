#!/bin/bash
set -euo pipefail

artifact_dir=$(cd -- "$(dirname -- "$0")" && pwd)
container_name=${HPM_CONTAINER_NAME:-HPM-Docker}
docker_args=(--security-opt seccomp=unconfined --privileged --network host
  --detach -i --mount "type=bind,src=$artifact_dir,dst=/AE-Folder"
  --workdir=/AE-Folder --name="$container_name" --cap-add=ALL)

if [[ -n "${HPM_CPUSET:-}" ]]; then
  docker_args+=(--cpuset-cpus="$HPM_CPUSET")
fi
if [[ -n "${HPM_CPUS:-}" ]]; then
  docker_args+=(--cpus="$HPM_CPUS")
fi
for variable in HPM_LSF_JOB_ID LSB_DJOB_NUMPROC PYTHONUNBUFFERED; do
  if [[ -n "${!variable:-}" ]]; then
    docker_args+=(--env "$variable=${!variable}")
  fi
done

if docker container inspect "$container_name" >/dev/null 2>&1; then
  if (( $# > 0 )); then
    printf 'Batch container already exists: %s\n' "$container_name" >&2
    exit 1
  fi
  if [[ "$(docker inspect -f '{{.State.Running}}' "$container_name")" != true ]]; then
    docker start "$container_name" >/dev/null
  fi
else
  docker run "${docker_args[@]}" ae-docker-image
fi

# The bind-mounted checkout is owned by the host user, not container root.
# Trust only this artifact path; do not disable Git ownership checks globally.
docker exec "$container_name" /bin/bash -c '
  if ! git config --global --get-all safe.directory | grep -Fxq /AE-Folder; then
    git config --global --add safe.directory /AE-Folder
  fi
'

if (( $# > 0 )); then
  exec docker exec -i "$container_name" "$@"
else
  exec docker exec -it "$container_name" /bin/bash
fi
