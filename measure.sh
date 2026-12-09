output_dir="results/$(date +%Y%m%d-%H%M%S)"
mkdir -p "$output_dir"

for run in 1 2 3 4 5; do
  for size in 64 256 512; do
    microk8s kubectl -n ping-pong exec sender -- \
      /tmp/sender net1 "$size" \
      > "$output_dir/size-${size}-run-${run}.txt"
  done
done

rg '^RTT:' "$output_dir"