#!/usr/bin/env python3
import socket
import time

# Configuration matching your C source code
HAMLIB_HOST = "127.0.0.1"  # Matches serverAddr.sin_addr.s_addr
HAMLIB_PORT = 4532         # Matches htons(4532)
TARGET_FREQ_HZ = 14250000  # Target frequency (e.g., 14.250 MHz)


def set_sdr_frequency(host, port, frequency):
    # Construct command string: 'F <frequency>\n'
    # The code's hamlib_handler parses until it hits '\n'
    # interpret_command calls hamlib_set_freq(cmd + 2) when matching 'F'
    command = f"F {frequency}\n"

    print(f"Connecting to SDR backend at {host}:{port}...")

    try:
        # Open standard TCP connection
        with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as s:
            s.connect((host, port))
            print("Connected successfully.")

            # Flush any initial greeting or state if required
            s.settimeout(2.0)

            # Send the set frequency command
            print(f"Sending frequency change: {command.strip()}")
            s.sendall(command.encode("utf-8"))

            # The backend's hamlib_set_freq always responds with "RPRT 0\n"
            response = s.recv(1024).decode("utf-8")
            print(f"Backend response: {response.strip()}")

            # Optional: Ask the radio to confirm its current frequency
            print("Verifying frequency change...")
            s.sendall(b"f\n")
            verify_response = s.recv(1024).decode("utf-8")
            print(f"Current reported frequency: {verify_response.strip()} Hz")

    except ConnectionRefusedError:
        print(
            "Error: Connection refused. Ensure your SDR C application is running and listening on port 4532."
        )
    except socket.timeout:
        print("Error: The operation timed out waiting for a reply.")
    except Exception as e:
        print(f"An unexpected error occurred: {e}")


if __name__ == "__main__":
    set_sdr_frequency(HAMLIB_HOST, HAMLIB_PORT, TARGET_FREQ_HZ)

