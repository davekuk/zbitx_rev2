#!/bin/bash
# setup-ap.sh — Configure simultaneous WiFi AP + STA on Raspberry Pi Zero 2W (Raspbian Buster)
#
# Creates a virtual AP interface (uap0) on top of the existing wlan0 WiFi client.
# AP SSID: zbitx  |  Password: zbitx12345  |  Gateway: 192.168.4.1
#
# Run as root or with sudo:
#   sudo bash setup-ap.sh

set -e

AP_SSID="zbitx"
AP_PASS="zbitx12345"
AP_IP="192.168.4.1"
AP_DHCP_START="192.168.4.2"
AP_DHCP_END="192.168.4.20"
AP_IFACE="uap0"
STA_IFACE="wlan0"

# ── Colour helpers ────────────────────────────────────────────────────────────
RED='\033[0;31m'; GREEN='\033[0;32m'; YELLOW='\033[1;33m'; NC='\033[0m'
info()  { echo -e "${GREEN}[INFO]${NC}  $*"; }
warn()  { echo -e "${YELLOW}[WARN]${NC}  $*"; }
error() { echo -e "${RED}[ERROR]${NC} $*" >&2; }
die()   { error "$*"; exit 1; }

# ── Step 10: Verify ───────────────────────────────────────────────────────────
echo ""
info "=== Verification ==="

UAP_IP=$(ip addr show "$AP_IFACE" 2>/dev/null | awk '/inet /{print $2}')
STA_IP=$(ip addr show "$STA_IFACE" 2>/dev/null | awk '/inet /{print $2}')
AP_CHANNEL=$(iw dev "$AP_IFACE" info 2>/dev/null | awk '/channel/{print $2}')
AP_SSID_CHK=$(iw dev "$AP_IFACE" info 2>/dev/null | awk '/ssid/{print $2}')
SVCS=$(systemctl is-active hostapd dnsmasq uap0 2>/dev/null | paste -sd,)

echo "  Services (hostapd,dnsmasq,uap0): $SVCS"
echo "  $STA_IFACE (client): ${STA_IP:-NOT ASSIGNED}"
echo "  $AP_IFACE  (AP):     ${UAP_IP:-NOT ASSIGNED}"
echo "  AP SSID:    ${AP_SSID_CHK:-unknown}"
echo "  AP channel: ${AP_CHANNEL:-unknown}"
echo ""

if [[ "$UAP_IP" == "${AP_IP}/24" ]] && systemctl is-active --quiet hostapd; then
    info "Setup complete. WiFi AP '${AP_SSID}' is broadcasting on ${AP_IP}"
    info "Clients connect with password '${AP_PASS}'"
    info "DHCP range: ${AP_DHCP_START} – ${AP_DHCP_END}"
else
    error "Something may not be working. Check logs with:"
    error "  journalctl -u hostapd -u dnsmasq -u uap0 -n 30"
    exit 1
fi

