#!/bin/bash
set -e

# -------- Configuration --------
SERVER_URL="http://10.167.236.93/test100mb.txt"
HTTP3_CURL="/snap/bin/curl"
RUNS=5
OUTPUT_DIR="$(pwd)"
INTERFACE="wlo1"
BANDWIDTH="1mbit"   # Limited bandwidth

# -------- Applying bandwidth limit --------
echo "================== Setting Network Status =================="
echo "Interface: $INTERFACE"
# Removing any existing qdisc
sudo tc qdisc del dev $INTERFACE root 2>/dev/null || true
# Applying 1 Mbps bandwidth limit
sudo tc qdisc add dev $INTERFACE root tbf rate $BANDWIDTH burst 32kbit latency 400ms
echo "Bandwidth limited to $BANDWIDTH."
echo "Current network qdisc:"
tc qdisc show dev $INTERFACE
echo ""

# -------- Helper: run downloads --------
run_download() {
    local protocol=$1
    local raw_file="${protocol}_raw.txt"
    local formatted_file="${protocol}_bw.txt"

    echo "================== Running $protocol downloads =================="
    for i in $(seq 1 $RUNS); do
        echo "Run $i/$RUNS..."
        if [[ "$protocol" == "HTTP3" ]]; then
            $HTTP3_CURL -w "@curl-format.txt" -o /dev/null -s "$SERVER_URL" >> "$OUTPUT_DIR/$raw_file"
        elif [[ "$protocol" == "HTTP2" ]]; then
            curl -w "@curl-format.txt" --http2 -o /dev/null -s "$SERVER_URL" >> "$OUTPUT_DIR/$raw_file"
        else
            curl -w "@curl-format.txt" -o /dev/null -s "$SERVER_URL" >> "$OUTPUT_DIR/$raw_file"
        fi
    done

    echo "Formatting raw results..."
    awk -F': *' '
    /total_time/ {print "total_time:", $2 " s"}
    /latency/ {print "latency:", $2 " s"}
    /download_MB/ {printf "download_MB: %.2f MB\n", $2/1048576}
    /throughput_MBps/ {printf "throughput_MBps: %.2f MB/s\n\n", $2/1048576}
    ' "$OUTPUT_DIR/$raw_file" > "$OUTPUT_DIR/$formatted_file"

    echo "$protocol downloads complete."
    echo ""
}

# -------- Main --------
echo "================== Starting Download Tests (Limited Bandwidth) =================="
echo ""

run_download HTTP1
run_download HTTP2
run_download HTTP3

# -------- Resetting network --------
echo "================== Resetting Network =================="
sudo tc qdisc del dev $INTERFACE root 2>/dev/null || true
echo "Network reset to normal."

echo "================== All Downloads Complete =================="
echo "Results saved in the current folder."
