#include <stdio.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <string.h>
#include <arpa/inet.h>
#include <stdlib.h>
#include <errno.h>
#include <fcntl.h>
#include <complex.h>
#include <math.h>
#include <fftw3.h>
#include "sdr.h"
#include "sdr_ui.h"

#define MAX_CLIENTS 10
#define MAX_DATA 1000

static int welcome_socket = -1;
static int client_sockets[MAX_CLIENTS];
char client_buffers[MAX_CLIENTS][MAX_DATA];
int client_ptrs[MAX_CLIENTS];
static int active_respond_socket = -1;
int in_tx = 0;

// External functions provided by sbitx core
void hamlib_tx(int tx_on);
long get_freq();
void cmd_exec(char *cmd);

// Copied from gqrx configuration layout
// FIXED: Complete official rigctl protocol footprint required by WSJT-X / Hamlib
static char dump_state_response[] = 
"0\n"                     // rigctl protocol version
"2\n"                     // rigctl model (NET rigctl)
"1\n"                     // ITU Region
// RX Frequency Ranges: start, end, modes, low_power, high_power, vfo, ant
"100000 30000000 0x2ef -1 -1 0x1 0x0\n" 
"0 0 0 0 0 0 0\n"         // End of RX ranges
// TX Frequency Ranges: start, end, modes, low_power, high_power, vfo, ant
"100000 30000000 0x2ef 1000 100000 0x1 0x0\n" 
"0 0 0 0 0 0 0\n"         // End of TX ranges
// Tuning steps: modes, tuning_step
"0x2ef 1\n"
"0 0\n"                   // End of tuning steps
// Filter sizes: modes, width
"0x82 500\n"              // CW normal
"0x0c 2700\n"             // SSB normal
"0 0\n"                   // End of filter sizes
"0\n"                     // max_rit
"0\n"                     // max_xit
"0\n"                     // max_ifshift
"0\n"                     // announces
"0\n"                     // preamp list
"0\n"                     // attenuator list
"0x40000020\n"            // get_functions bit field
"0x40000020\n"            // set_functions bit field
"0x40000020\n"            // get_level bit field (SQL | STRENGTH)
"0x20\n"                  // set_level bit field
"0\n"                     // get_parm bit field
"0\n";                    // set_parm bit field

// Forward declaration for dynamic socket re-initialization
void hamlib_start();

// 1. Core utility operations placed first so consumer components can see them
int check_cmd(char *cmd, char *token){
    if (strstr(cmd, token) == cmd) return 1;
    else return 0;
}

void send_response(char *response){
    if (active_respond_socket != -1) {
        send(active_respond_socket, response, strlen(response), 0);
    }
}

void send_freq(){
    char response[32];
    sprintf(response, "%d\n", get_freq());
    send_response(response);
}

void hamlib_set_freq(char *f){
    long freq = 0;
    char cmd[50];
    
    if (strstr(f, "VFOA") != NULL) {
        char *vfo_ptr = strstr(f, "VFOA");
        freq = atol(vfo_ptr + 5); 
    } else if (strstr(f, "VFOB") != NULL) {
        char *vfo_ptr = strstr(f, "VFOB");
        freq = atol(vfo_ptr + 5);
    } else {
        freq = atol(f);
    }

    if (freq > 0) {
        send_response("RPRT 0\n");
        sprintf(cmd, "freq %ld", freq);
        cmd_exec(cmd);
    } else {
        send_response("RPRT 1\n");
    }
}

void tx_control(int s){
    if (s == 1){ in_tx = 1; hamlib_tx(in_tx); }
    if (s == 0){ in_tx = 0; hamlib_tx(in_tx); }
    if (s != -1) send_response("RPRT 0\n");
    if (in_tx == 1) send_response("1\n");
    else send_response("0\n");

    // WSJT-X requires a confirmation receipt for a PTT change
    send_response("RPRT 0\n");
}
// 2. Command Processing Logic Block
void interpret_command(char *cmd){
    int len = strlen(cmd);
    while(len > 0 && (cmd[len-1] == '\r' || cmd[len-1] == '\n' || cmd[len-1] == ' ')) {
        cmd[--len] = '\0';
    }
    if (len == 0) return;

    // Intercept Hamlib Power Status checks
    if (check_cmd(cmd, "\\get_powerstat") || !strcmp(cmd, "y")) {
        send_response("1\n"); // 1 = RIG_POWER_ON
    }
    else if (check_cmd(cmd, "\\chk_vfo")) {
        send_response("CHKVFO 1\n");
    }
    else if (check_cmd(cmd, "\\dump_state")) {
        send_response(dump_state_response);
    }
    else if (check_cmd(cmd, "V")) {
        send_response("RPRT 0\n"); // Acknowledge manual set-VFO commands
    }
    // FIX: Properly handle both upper and lower case 'v' queries from rigctl
    else if (check_cmd(cmd, "v") || check_cmd(cmd, "\\get_vfo")) {
        send_response("VFOA\n"); // Tell rigctl it's currently on VFO A
    }
    else if (!strcmp(cmd, "m VFOA") || !strncmp(cmd, "m VFOA", 6)) {
        send_response("USB\n3000\n");
    }
    else if (check_cmd(cmd, "m")) {
        send_response("USB\n3000\n"); 
    }
    else if (check_cmd(cmd, "f")) {
        send_freq();
    }
    

    else if (check_cmd(cmd, "F")) {
        hamlib_set_freq(cmd + 2);
    }
    // Handles changing the PTT state (T 1 / T 0)
    else if (check_cmd(cmd, "T")) {
        if (strchr(cmd, '1')) {
            tx_control(1);
        } else {
            tx_control(0);
        }
    }
    // FIX: Handles checking the current PTT state (t / \get_ptt)
    // WSJT-X continuously requests this during transmission to verify the rig is keyed
    else if (check_cmd(cmd, "t") || check_cmd(cmd, "\\get_ptt")) {
        if (in_tx == 1) {
            send_response("1\n"); // Confirming: Yes, we are actively transmitting
        } else {
            send_response("0\n"); // Confirming: No, we are in receive mode
        }
    }
    else if (check_cmd(cmd, "s")) {



        send_response("0\n");
    }
    else if (check_cmd(cmd, "t")) {
        tx_control(-1);
    }
    // FIX: Catch the disconnect or clean-exit token seamlessly 
    else if (check_cmd(cmd, "t")) {
        tx_control(-1);
    }
    // FIX: Explicitly acknowledge the close/quit sequence to prevent the client timeout
    else if (check_cmd(cmd, "q") || check_cmd(cmd, "\\q") || check_cmd(cmd, "c")) {
        send_response("RPRT 0\n"); 
    }
    else {
        printf("Hamlib: Unrecognized command [%s]\n", cmd);
    }  
}

// 3. Network Vector Demultiplexing Blocks
void hamlib_handler(char *data, int len, int client_idx){
    active_respond_socket = client_sockets[client_idx];
    
    for (int i = 0; i < len; i++){
        if (data[i] == '\n' || data[i] == '\r'){
            if (client_ptrs[client_idx] > 0) {
                client_buffers[client_idx][client_ptrs[client_idx]] = 0;
                client_ptrs[client_idx] = 0; 
                interpret_command(client_buffers[client_idx]);
            }
        } else if (client_ptrs[client_idx] < (MAX_DATA - 1)){
            client_buffers[client_idx][client_ptrs[client_idx]] = data[i];
            client_ptrs[client_idx]++;
        }
    }
}

void hamlib_start(){
    struct sockaddr_in serverAddr;
    int reuse = 1;

    for (int i = 0; i < MAX_CLIENTS; i++) {
        client_sockets[i] = -1;
        client_ptrs[i] = 0;
        memset(client_buffers[i], 0, MAX_DATA);
    }

    welcome_socket = socket(PF_INET, SOCK_STREAM | SOCK_NONBLOCK, 0);
    if (welcome_socket < 0) return;

    setsockopt(welcome_socket, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));

    serverAddr.sin_family = AF_INET;
    serverAddr.sin_port = htons(4532);
    serverAddr.sin_addr.s_addr = htonl(INADDR_ANY);
    memset(serverAddr.sin_zero, '\0', sizeof serverAddr.sin_zero);

    if (bind(welcome_socket, (struct sockaddr *) &serverAddr, sizeof(serverAddr)) < 0) {
        close(welcome_socket);
        welcome_socket = -1;
        return;
    }
    listen(welcome_socket, 5);
}

void hamlib_slice(){
    struct sockaddr_storage server_storage;
    socklen_t addr_size;
    int e, len;
    char buffer[1024];

    if (welcome_socket == -1) {
        hamlib_start();
        return; 
    }

    addr_size = sizeof server_storage;
    e = accept(welcome_socket, (struct sockaddr *) &server_storage, &addr_size);
    if (e != -1) {
        int stored = 0;
        for (int i = 0; i < MAX_CLIENTS; i++) {
            if (client_sockets[i] == -1) {
                client_sockets[i] = e;
                client_ptrs[i] = 0;
                fcntl(client_sockets[i], F_SETFL, fcntl(client_sockets[i], F_GETFL) | O_NONBLOCK);
                stored = 1;
                break;
            }
        }
        if (!stored) close(e);
    }

    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (client_sockets[i] != -1) {
            len = recv(client_sockets[i], buffer, sizeof(buffer) - 1, 0);
            if (len > 0) {
                buffer[len] = 0;
                hamlib_handler(buffer, len, i);
            } else if (len == 0) {
                close(client_sockets[i]);
                client_sockets[i] = -1;
                client_ptrs[i] = 0;
            } else {
                if (errno == EAGAIN || errno == EWOULDBLOCK) continue;
                close(client_sockets[i]);
                client_sockets[i] = -1;
                client_ptrs[i] = 0;
            }
        }
    }
}

