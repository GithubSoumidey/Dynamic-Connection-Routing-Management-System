// ══════════════════════════════════════════════════════════════
//  DCRMS — node_app.cpp
//  Node Client Console
//
//  Login  : Node ID  +  Password
//  Actions: set state, set redirect target, set redirect policy,
//           send messages, view status
// ══════════════════════════════════════════════════════════════
#include "../include/Common.h"
#include "../include/Logger.h"
#include "../include/AuthenticationManager.h"

// ── Background receive thread ──────────────────────────────────
void receiveMessages(int socketFD) {
    char buffer[BUFFER_SIZE];
    while (true) {
        memset(buffer, 0, BUFFER_SIZE);
        ssize_t bytes = recv(socketFD, buffer, BUFFER_SIZE, 0);
        if (bytes <= 0) {
            std::cout << "\n";
            UI::divider('=');
            UI::info("Connection closed by server. Session ended.");
            UI::divider('=');
            std::cout << "\n";
            exit(0);
        }
        std::string msg(buffer);
        std::cout << "\n";
        UI::divider('-');
        UI::info("SERVER  >>  " + msg);
        UI::divider('-');
        std::cout << "  Choice: " << std::flush;
    }
}

static void printBanner() {
    std::cout << "\n\n";
    UI::divider('=');
    std::cout << "       DCRMS  —  Dynamic Connection Routing & Management System\n";
    std::cout << "                        NODE CLIENT CONSOLE\n";
    UI::divider('=');
    std::cout << "\n";
}

static void showSummary(const NodeRecord &node) {
    UI::header("NODE SESSION SUMMARY");
    std::cout << "\n";
    UI::info("  Node ID         :  " + std::to_string(node.nodeID));
    UI::info("  Node Name       :  " + node.nodeName);
    UI::info("  Final State     :  " + node.state);
    UI::info("  Redirect Target :  " +
        (node.redirectTarget == 0 ? "None"
                                  : std::to_string(node.redirectTarget)));
    UI::info("  Redirect Policy :  " + node.redirectPolicy);
    std::cout << "\n";
    UI::divider('=');
    UI::info("Session ended. Goodbye.");
    UI::divider('=');
    std::cout << "\n";
}

static void showStatus(const NodeRecord &node) {
    UI::subHeader("CURRENT NODE STATUS");
    UI::info("  Node ID         :  " + std::to_string(node.nodeID));
    UI::info("  Node Name       :  " + node.nodeName);
    UI::info("  State           :  " + node.state);
    UI::info("  Redirect Target :  " +
        (node.redirectTarget == 0 ? "None"
                                  : std::to_string(node.redirectTarget)));
    UI::info("  Redirect Policy :  " + node.redirectPolicy);
}

// ─────────────────────────────────────────────────────────────
int main() {

    system("mkdir -p storage");
    Logger::setVerbosity(LOG_OPERATIONAL);
    printBanner();

    NodeRecord node;
    int loginChoice;

    UI::info("Select an option:");
    std::cout << "\n";
    UI::info("  [1]  Register New Node");
    UI::info("  [2]  Login to Existing Node");
    std::cout << "\n";
    UI::prompt("Choice");
    std::cin >> loginChoice;
    std::cout << "\n";

    if (loginChoice == 1) {
        UI::subHeader("NODE REGISTRATION");
        UI::prompt("Node ID   "); std::cin >> node.nodeID;
        UI::prompt("Node Name "); std::cin >> node.nodeName;
        UI::prompt("Password  "); std::cin >> node.password;
        node.state          = AVAILABLE;
        node.redirectTarget = 0;
        node.redirectPolicy = POLICY_LOCAL;

    } else if (loginChoice == 2) {
        UI::subHeader("NODE LOGIN");
        int inputID; std::string inputPass;
        UI::prompt("Node ID  "); std::cin >> inputID;
        UI::prompt("Password "); std::cin >> inputPass;

        AuthenticationManager auth;
        node = auth.getNodeByCredentials(inputID, inputPass);
        if (node.nodeID == 0) {
            UI::err("Authentication failed. Invalid Node ID or password.");
            return 1;
        }
        std::cout << "\n";
        UI::ok("Authenticated  —  Node " + std::to_string(node.nodeID)
               + "  (" + node.nodeName + ")");
    } else {
        UI::err("Invalid selection. Exiting.");
        return 1;
    }

    // ── Connect to server ──────────────────────────────────────
    int clientSocket = socket(AF_INET, SOCK_STREAM, 0);
    if (clientSocket < 0) { UI::err("socket() failed."); return 1; }

    sockaddr_in serverAddr{};
    serverAddr.sin_family = AF_INET;
    serverAddr.sin_port   = htons(SERVER_PORT);
    inet_pton(AF_INET, "127.0.0.1", &serverAddr.sin_addr);

    std::cout << "\n";
    UI::info("Connecting to DCRMS Server on port "
             + std::to_string(SERVER_PORT) + " ...");

    if (connect(clientSocket, (sockaddr*)&serverAddr,
                sizeof(serverAddr)) < 0) {
        UI::err("Cannot connect to server. Is server_app running?");
        return 1;
    }
    UI::ok("Connected to server.");

    // ── Handshake ──────────────────────────────────────────────
    std::string regMsg =
        std::to_string(node.nodeID) + " "
        + node.nodeName + " " + node.password;
    send(clientSocket, regMsg.c_str(), regMsg.size(), 0);

    // ── Wait for server acknowledgement before entering menu ───
    // The server replies either "REGISTERED" (success) or
    // "ERR: ..." (blocked / duplicate / auth failure).
    {
        char ackBuf[BUFFER_SIZE];
        memset(ackBuf, 0, BUFFER_SIZE);
        ssize_t ackBytes = recv(clientSocket, ackBuf, BUFFER_SIZE, 0);
        if (ackBytes <= 0) {
            UI::err("Server closed the connection unexpectedly during handshake.");
            close(clientSocket);
            return 1;
        }
        std::string ack(ackBuf);
        if (ack.rfind("ERR:", 0) == 0) {          // starts with "ERR:"
            UI::err(ack.substr(5));                // strip "ERR: " prefix
            close(clientSocket);
            return 1;
        }
        // "REGISTERED" — fall through to menu
    }

    // ── Background receive thread ──────────────────────────────
    std::thread recvThread(receiveMessages, clientSocket);
    recvThread.detach();

    // ── Control menu ───────────────────────────────────────────
    while (true) {

        std::cout << "\n";
        UI::divider('=');
        std::cout << "       NODE [" << node.nodeID << "]  "
                  << node.nodeName
                  << "  |  State: " << node.state
                  << "  |  Policy: " << node.redirectPolicy << "\n";
        UI::divider('=');
        std::cout << "\n";
        UI::info("  [1]  Set State  :  AVAILABLE");
        UI::info("  [2]  Set State  :  BUSY");
        UI::info("  [3]  Set Redirect Target");
        UI::info("  [4]  Set Redirect Policy  (GLOBAL / LOCAL / DISABLED / TIMEOUT)");
        UI::info("  [5]  Send Message to Another Node");
        UI::info("  [6]  View My Status");
        UI::info("  [8]  Set Timeout Window  (for TIMEOUT policy, in seconds)");
        UI::info("  [7]  Exit");
        std::cout << "\n";
        UI::prompt("Choice");

        int choice;
        if (!(std::cin >> choice)) break;
        std::cout << "\n";

        // [1] AVAILABLE
        if (choice == 1) {
            send(clientSocket, "STATUS AVAILABLE", 16, 0);
            node.state = AVAILABLE;
            UI::ok("State set to AVAILABLE.");

        // [2] BUSY
        } else if (choice == 2) {
            send(clientSocket, "STATUS BUSY", 11, 0);
            node.state = BUSY;
            UI::ok("State set to BUSY.");

        // [3] Redirect target
        } else if (choice == 3) {
            UI::subHeader("SET REDIRECT TARGET");
            UI::info("When redirect policy triggers, incoming messages");
            UI::info("will be forwarded to the target node.");
            int redirectID;
            UI::prompt("Redirect to Node ID");
            std::cin >> redirectID;
            std::string m = "REDIRECT " + std::to_string(redirectID);
            send(clientSocket, m.c_str(), m.size(), 0);
            node.redirectTarget = redirectID;
            UI::ok("Redirect target set to Node "
                   + std::to_string(redirectID) + ".");

        // [4] Redirect policy
        } else if (choice == 4) {
            UI::subHeader("SET REDIRECT POLICY");
            std::cout << "\n";
            UI::info("  [1]  GLOBAL   — Always redirect all incoming messages");
            UI::info("  [2]  LOCAL    — Redirect only when state is BUSY  (default)");
            UI::info("  [3]  DISABLED — Never redirect; deliver directly");
            UI::info("  [4]  TIMEOUT  — Redirect when node is silent beyond timeout window");
            std::cout << "\n";
            UI::prompt("Choice");
            int pc; std::cin >> pc;
            std::string pol;
            if      (pc == 1) pol = POLICY_GLOBAL;
            else if (pc == 2) pol = POLICY_LOCAL;
            else if (pc == 3) pol = POLICY_DISABLED;
            else if (pc == 4) pol = POLICY_TIMEOUT;
            else { UI::warn("Invalid selection."); continue; }
            std::string m = "POLICY " + pol;
            send(clientSocket, m.c_str(), m.size(), 0);
            node.redirectPolicy = pol;
            UI::ok("Redirect policy set to " + pol + ".");

        // [5] Send message
        } else if (choice == 5) {
            UI::subHeader("SEND MESSAGE");
            int target; std::string message;
            UI::prompt("Target Node ID");
            std::cin >> target;
            std::cin.ignore();
            UI::prompt("Message       ");
            std::getline(std::cin, message);
            if (target == node.nodeID) {
                UI::warn("Cannot send a message to yourself.");
                continue;
            }
            std::string m =
                "MESSAGE " + std::to_string(target) + " " + message;
            send(clientSocket, m.c_str(), m.size(), 0);
            UI::ok("Message dispatched to Node "
                   + std::to_string(target) + ".");

        // [6] Status
        } else if (choice == 6) {
            showStatus(node);

        // [8] Set timeout window
        } else if (choice == 8) {
            UI::subHeader("SET TIMEOUT WINDOW");
            UI::info("When policy is TIMEOUT, messages inbound to this node");
            UI::info("will redirect if it has been silent for this many seconds.");
            int secs;
            UI::prompt("Timeout (seconds)");
            std::cin >> secs;
            if (secs < 1) { UI::warn("Must be >= 1."); continue; }
            std::string m = "TIMEOUT " + std::to_string(secs);
            send(clientSocket, m.c_str(), m.size(), 0);
            node.timeoutSeconds = secs;
            UI::ok("Timeout window set to " + std::to_string(secs) + " seconds.");

        // [7] Exit
        } else if (choice == 7) {
            close(clientSocket);
            break;

        } else {
            UI::warn("Unknown option. Enter a number from the menu.");
        }
    }

    showSummary(node);
    return 0;
}
