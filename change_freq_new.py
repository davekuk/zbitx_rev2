#!/usr/bin/env python3
import argparse
import socket
import sys

HAMLIB_HOST = "127.0.0.1"
HAMLIB_PORT = 4532


def parse_frequency(freq_str):
    """Converts user input string (Hz or MHz) into an integer Hz value."""
    try:
        if "." in freq_str:
            freq_mhz = float(freq_str)
            return int(freq_mhz * 1_000_000)
        return int(freq_str)
    except ValueError:
        print(f"Error: '{freq_str}' is not a valid numeric frequency.")
        sys.exit(1)


def set_sdr_frequency(host, port, frequency):
    command = f"F {frequency}\n"

    print(f"Connecting to SDR backend at {host}:{port}...")
    try:
        with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as s:
            # RESET/FREE PORT OPTION:
            # Forces the OS to free up the socket resources instantly upon closing
            s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)

            s.connect((host, port))
            print("Connected.")

            # Send the set frequency command
            print(f"Sending: {command.strip()} Hz")
            s.sendall(command.encode("utf-8"))

            # Read the mandatory 'RPRT 0\n' response
            response = s.recv(1024).decode("utf-8")
            print(f"Backend acknowledgement: {response.strip()}")

            # Send 'f\n' to trigger get_freq()
            s.sendall(b"f\n")
            verify_response = s.recv(1024).decode("utf-8")
            print(f"Verified current frequency: {verify_response.strip()} Hz")

        # Connection is now fully closed and the port state is reset
        print("Connection closed cleanly and port freed. Exiting.")

    except ConnectionRefusedError:
        print(
            "Error: Connection refused. Is your C application running and listening?"
        )
    except Exception as e:
        print(f"An error occurred: {e}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(
        description="Change SDR frequency via raw Hamlib TCP protocol."
    )
    parser.add_argument(
        "frequency",
        type=str,
        help="Target frequency. Can be in Hz (e.g., 7050000) or MHz (e.g., 7.050)",
    )

    args = parser.parse_args()
    target_hz = parse_frequency(args.frequency)
    set_sdr_frequency(HAMLIB_HOST, HAMLIB_PORT, target_hz)

