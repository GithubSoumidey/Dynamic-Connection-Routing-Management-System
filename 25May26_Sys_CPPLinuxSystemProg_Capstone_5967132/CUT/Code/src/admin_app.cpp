// ══════════════════════════════════════════════════════════════
//  DCRMS — admin_app.cpp
//  Administrative Console
//
//  Admin login : username + password  (admins.dat)
//
//  ── Admin capabilities ──────────────────────────────────────
//    [1]  Set any node → AVAILABLE        (live on server)
//    [2]  Set any node → BUSY             (live on server)
//    [3]  Set redirect target for a node  (live on server)
//    [4]  Set redirect policy for a node  (live on server)
//    [5]  Send message to a node          (via server)
//    [6]  View all registered nodes
//    [7]  Register new node
//    [8]  Deregister node  (disk removal + live kick)
//    [9]  Block node       (live kick + refuse reconnects)
//    [10] Unblock node     (restore access)
//    [11] View blocked nodes
//    [12] View Telemetry Log
//    [13] View Session Log
//    [14] View Routing Policy Log
// ══════════════════════════════════════════════════════════════
#include "../include/Common.h"
#include "../include/Logger.h"
#include "../include/DataManager.h"
#include "../include/AuthenticationManager.h"

// ── Globals ────────────────────────────────────────────────────
DataManager dataManager;

// ══════════════════════════════════════════════════════════════
//  Send a one-shot admin control command to the server.
//  The server fast-paths any message whose first token starts
//  with "ADMIN_" — no node registration needed.
// ══════════════════════════════════════════════════════════════
static bool sendAdminCmd(const std::string &cmd) {
    int sock = socket(AF_INET, SOCK_STREAM, 0);
    if (sock < 0) return false;

    sockaddr_in sa{};
    sa.sin_family = AF_INET;
    sa.sin_port   = htons(SERVER_PORT);
    inet_pton(AF_INET, "127.0.0.1", &sa.sin_addr);

    if (connect(sock, (sockaddr*)&sa, sizeof(sa)) != 0) {
        close(sock);
        UI::warn("Server is offline — change saved to disk only.");
        return false;
    }

    send(sock, cmd.c_str(), cmd.size(), 0);

    // Read server acknowledgement (optional — best-effort)
    char ack[BUFFER_SIZE]{};
    recv(sock, ack, BUFFER_SIZE - 1, 0);

    usleep(50000);
    close(sock);
    return true;
}

// ══════════════════════════════════════════════════════════════
//  Banners
// ══════════════════════════════════════════════════════════════
static void printBanner() {
    std::cout << "\n\n";
    std::cout << "  ================================================================\n";
    std::cout << "   DCRMS  —  Dynamic Connection Routing & Management System\n";
    std::cout << "                   Administrative Console\n";
    std::cout << "  ================================================================\n";
    std::cout << "\n";
}

static void showSummary(const std::string &user) {
    std::cout << "\n";
    std::cout << "  ================================================================\n";
    std::cout << "   Session Summary  —  Administrator : " << user << "\n";
    std::cout << "  ================================================================\n";
    std::cout << "   Admin session ended. Goodbye.\n";
    std::cout << "  ================================================================\n";
    std::cout << "\n";
}

// ══════════════════════════════════════════════════════════════
//  Menu
// ══════════════════════════════════════════════════════════════
static void printMenu(const std::string &adminUser) {
    std::cout << "\n\n";

    // ── Header ──────────────────────────────────────────────────
    std::cout << "  ================================================================\n";
    std::cout << "   DCRMS  —  Administrative Control Panel\n";
    std::cout << "   Administrator : " << adminUser << "\n";
    std::cout << "  ================================================================\n";

    // ── MONITORING ──────────────────────────────────────────────
    std::cout << "\n";
    std::cout << "   -- MONITORING --\n";
    std::cout << "   1.  View All Registered Nodes\n";
    std::cout << "   2.  View Blocked Nodes\n";
    std::cout << "   3.  View Telemetry Log\n";
    std::cout << "   4.  View Session Log\n";
    std::cout << "   5.  View Routing Policy Log\n";

    // ── NODE STATE CONTROL ──────────────────────────────────────
    std::cout << "\n";
    std::cout << "   -- NODE STATE CONTROL --\n";
    std::cout << "    1.  Set Node  ->  AVAILABLE\n";
    std::cout << "    2.  Set Node  ->  BUSY\n";
    std::cout << "    3.  Set Redirect Target   for a Node\n";
    std::cout << "    4.  Set Redirect Policy   for a Node  (GLOBAL/LOCAL/DISABLED/TIMEOUT)\n";
    std::cout << "    5.  Send Message           to a Node\n";
    std::cout << "    6.  Set Timeout Window    for a Node  (TIMEOUT policy)\n";

    // ── NODE MANAGEMENT ─────────────────────────────────────────
    std::cout << "\n";
    std::cout << "   -- NODE MANAGEMENT --\n";
    std::cout << "    7.  Register New Node\n";
    std::cout << "    8.  Deregister Node        (remove + disconnect)\n";
    std::cout << "    9.  Block Node             (kick + refuse reconnects)\n";
    std::cout << "   10.  Unblock Node           (restore access)\n";

    // ── SESSION ─────────────────────────────────────────────────
    std::cout << "\n";
    std::cout << "   -- SERVER --\n";
    std::cout << "    0.  Logout\n";

    std::cout << "\n";
    UI::prompt("Choice");
}

// ══════════════════════════════════════════════════════════════
//  [1] / [2]  Set state of any registered node  (live)
// ══════════════════════════════════════════════════════════════
static void adminSetNodeState(const std::string &state,
                               const std::string &adminUser) {
    UI::subHeader("SET NODE STATE  →  " + state);
    dataManager.showNodes();
    std::cout << "\n";
    int nodeID;
    UI::prompt("Target Node ID");
    std::cin >> nodeID;

    NodeRecord nr;
    if (!dataManager.getNode(nodeID, nr)) {
        UI::warn("Node " + std::to_string(nodeID) + " not found in registry.");
        return;
    }
    if (nr.state == BLOCKED) {
        UI::warn("Node " + std::to_string(nodeID) + " is blocked. Unblock it first.");
        return;
    }

    // 1. Persist to disk
    nr.state = state;
    dataManager.updateNode(nr);

    // 2. Push live to server  →  ADMIN_SET <id> STATE <value>
    std::string cmd = "ADMIN_SET " + std::to_string(nodeID) + " STATE " + state;
    bool live = sendAdminCmd(cmd);

    UI::ok("Node " + std::to_string(nodeID) + " state set to " + state + ".");
    if (live)
        UI::info("  Change applied live on server.");
    Logger::log(LOG_OPERATIONAL,
        "[ADMIN:" + adminUser + "] Set state Node "
        + std::to_string(nodeID) + " -> " + state);
}

// ══════════════════════════════════════════════════════════════
//  [3]  Set redirect target for any node  (live)
// ══════════════════════════════════════════════════════════════
static void adminSetNodeRedirectTarget(const std::string &adminUser) {
    UI::subHeader("SET REDIRECT TARGET FOR A NODE");
    dataManager.showNodes();
    std::cout << "\n";
    int nodeID;
    UI::prompt("Node ID");
    std::cin >> nodeID;

    NodeRecord nr;
    if (!dataManager.getNode(nodeID, nr)) {
        UI::warn("Node " + std::to_string(nodeID) + " not found.");
        return;
    }
    UI::info("  Current target  :  " +
        (nr.redirectTarget == 0 ? "None" : std::to_string(nr.redirectTarget)));
    int rID;
    UI::prompt("New redirect target Node ID  (0 = clear)");
    std::cin >> rID;

    nr.redirectTarget = rID;
    dataManager.updateNode(nr);
    dataManager.savePolicy(nodeID, rID, nr.redirectPolicy);

    std::string cmd = "ADMIN_SET " + std::to_string(nodeID)
                    + " REDIRECT " + std::to_string(rID);
    bool live = sendAdminCmd(cmd);

    UI::ok("Redirect target for Node " + std::to_string(nodeID)
           + " set to "
           + (rID == 0 ? "None" : "Node " + std::to_string(rID)) + ".");
    if (live)
        UI::info("  Change applied live on server.");
    Logger::log(LOG_OPERATIONAL,
        "[ADMIN:" + adminUser + "] Set redirect Node "
        + std::to_string(nodeID) + " -> " + std::to_string(rID));
}

// ══════════════════════════════════════════════════════════════
//  [4]  Set redirect policy for any node  (live)
// ══════════════════════════════════════════════════════════════
static void adminSetNodePolicy(const std::string &adminUser) {
    UI::subHeader("SET REDIRECT POLICY FOR A NODE");
    dataManager.showNodes();
    std::cout << "\n";
    int nodeID;
    UI::prompt("Node ID");
    std::cin >> nodeID;

    NodeRecord nr;
    if (!dataManager.getNode(nodeID, nr)) {
        UI::warn("Node " + std::to_string(nodeID) + " not found.");
        return;
    }
    std::cout << "\n";
    UI::info("  Current policy  :  " + nr.redirectPolicy);
    std::cout << "\n";
    UI::info("  [1]  GLOBAL   — Always redirect all incoming messages");
    UI::info("  [2]  LOCAL    — Redirect only when state is BUSY  (default)");
    UI::info("  [3]  DISABLED — Never redirect; deliver directly");
    UI::info("  [4]  TIMEOUT  — Redirect when node is silent beyond its timeout window");
    std::cout << "\n";
    UI::prompt("Choice");
    int pc; std::cin >> pc;

    std::string pol;
    if      (pc == 1) pol = POLICY_GLOBAL;
    else if (pc == 2) pol = POLICY_LOCAL;
    else if (pc == 3) pol = POLICY_DISABLED;
    else if (pc == 4) pol = POLICY_TIMEOUT;
    else { UI::warn("Invalid selection."); return; }

    nr.redirectPolicy = pol;
    dataManager.updateNode(nr);
    dataManager.savePolicy(nodeID, nr.redirectTarget, pol);

    std::string cmd = "ADMIN_SET " + std::to_string(nodeID) + " POLICY " + pol;
    bool live = sendAdminCmd(cmd);

    UI::ok("Redirect policy for Node " + std::to_string(nodeID)
           + " set to " + pol + ".");
    if (live)
        UI::info("  Change applied live on server.");
    Logger::log(LOG_OPERATIONAL,
        "[ADMIN:" + adminUser + "] Set policy Node "
        + std::to_string(nodeID) + " -> " + pol);
}

// ══════════════════════════════════════════════════════════════
//  [5]  Send message to a node via server
// ══════════════════════════════════════════════════════════════
static void adminSendMessage(const std::string &adminUser) {
    UI::subHeader("SEND MESSAGE TO NODE");
    dataManager.showNodes();
    std::cout << "\n";
    int target; std::string message;
    UI::prompt("Target Node ID");
    std::cin >> target;
    std::cin.ignore();
    UI::prompt("Message       ");
    std::getline(std::cin, message);

    // ADMIN_MSG <targetID> <text>
    std::string cmd = "ADMIN_MSG " + std::to_string(target) + " " + message;
    bool live = sendAdminCmd(cmd);

    if (live)
        UI::ok("Message dispatched to Node " + std::to_string(target) + ".");
    else
        UI::warn("Server offline — message could not be delivered.");
    Logger::log(LOG_OPERATIONAL,
        "[ADMIN:" + adminUser + "] Sent message to Node "
        + std::to_string(target));
}

// ══════════════════════════════════════════════════════════════
//  [7]  Register new node
// ══════════════════════════════════════════════════════════════
static void registerNode(const std::string &adminUser) {
    UI::subHeader("REGISTER NEW NODE");
    NodeRecord n;
    UI::prompt("Node ID   "); std::cin >> n.nodeID;

    NodeRecord existing;
    if (dataManager.getNode(n.nodeID, existing)) {
        UI::warn("Node " + std::to_string(n.nodeID)
                 + " already exists in the registry.");
        return;
    }
    UI::prompt("Node Name "); std::cin >> n.nodeName;
    UI::prompt("Password  "); std::cin >> n.password;
    n.state          = AVAILABLE;
    n.redirectTarget = 0;
    n.redirectPolicy = POLICY_LOCAL;

    dataManager.saveNode(n);
    UI::ok("Node " + std::to_string(n.nodeID)
           + " (" + n.nodeName + ") registered successfully.");
    Logger::log(LOG_OPERATIONAL,
        "[ADMIN:" + adminUser + "] Registered Node "
        + std::to_string(n.nodeID));
}

// ══════════════════════════════════════════════════════════════
//  [8]  Deregister node
// ══════════════════════════════════════════════════════════════
static void deregisterNode(const std::string &adminUser) {
    UI::subHeader("DEREGISTER NODE");
    UI::info("Removes the node from the registry permanently.");
    UI::info("If currently connected, it will be disconnected.");
    std::cout << "\n";
    dataManager.showNodes();
    std::cout << "\n";
    int nodeID;
    UI::prompt("Node ID to deregister");
    std::cin >> nodeID;

    sendAdminCmd("KICK_NODE " + std::to_string(nodeID));

    bool removed = dataManager.removeNode(nodeID);
    if (removed) {
        UI::ok("Node " + std::to_string(nodeID) + " deregistered.");
        UI::info("  Disconnect signal sent (if node was online).");
        Logger::log(LOG_OPERATIONAL,
            "[ADMIN:" + adminUser + "] Deregistered Node "
            + std::to_string(nodeID));
    } else {
        UI::warn("Node " + std::to_string(nodeID) + " not found in registry.");
    }
}

// ══════════════════════════════════════════════════════════════
//  [9]  Block node  (live kick + refuse reconnects)
// ══════════════════════════════════════════════════════════════
static void blockNode(const std::string &adminUser) {
    UI::subHeader("BLOCK NODE");
    UI::info("Blocked nodes cannot connect to the server.");
    UI::info("If currently connected they will be kicked immediately.");
    std::cout << "\n";
    dataManager.showNodes();
    std::cout << "\n";
    int nodeID;
    UI::prompt("Node ID to block");
    std::cin >> nodeID;

    if (dataManager.isBlocked(nodeID)) {
        UI::warn("Node " + std::to_string(nodeID) + " is already blocked.");
        return;
    }

    dataManager.blockNode(nodeID);
    NodeRecord nr;
    if (dataManager.getNode(nodeID, nr)) {
        nr.state = BLOCKED;
        dataManager.updateNode(nr);
    }

    sendAdminCmd("KICK_NODE " + std::to_string(nodeID));

    UI::ok("Node " + std::to_string(nodeID) + " blocked.");
    UI::info("  Node has been kicked and will be refused on reconnect.");
    Logger::log(LOG_OPERATIONAL,
        "[ADMIN:" + adminUser + "] Blocked Node "
        + std::to_string(nodeID));
}

// ══════════════════════════════════════════════════════════════
//  [10]  Unblock node
// ══════════════════════════════════════════════════════════════
static void unblockNode(const std::string &adminUser) {
    UI::subHeader("UNBLOCK NODE");
    dataManager.showBlocked();
    std::cout << "\n";
    int nodeID;
    UI::prompt("Node ID to unblock");
    std::cin >> nodeID;

    if (!dataManager.isBlocked(nodeID)) {
        UI::warn("Node " + std::to_string(nodeID) + " is not blocked.");
        return;
    }

    dataManager.unblockNode(nodeID);
    NodeRecord nr;
    if (dataManager.getNode(nodeID, nr)) {
        nr.state = AVAILABLE;
        dataManager.updateNode(nr);
    }

    UI::ok("Node " + std::to_string(nodeID) + " unblocked. It may now reconnect.");
    Logger::log(LOG_OPERATIONAL,
        "[ADMIN:" + adminUser + "] Unblocked Node "
        + std::to_string(nodeID));
}

// ══════════════════════════════════════════════════════════════
//  [15]  Set timeout window for a TIMEOUT-policy node  (live)
// ══════════════════════════════════════════════════════════════
static void adminSetNodeTimeout(const std::string &adminUser) {
    UI::subHeader("SET TIMEOUT WINDOW FOR A NODE");
    dataManager.showNodes();
    std::cout << "\n";
    int nodeID;
    UI::prompt("Node ID");
    std::cin >> nodeID;

    NodeRecord nr;
    if (!dataManager.getNode(nodeID, nr)) {
        UI::warn("Node " + std::to_string(nodeID) + " not found.");
        return;
    }
    UI::info("  Current timeout : " + std::to_string(nr.timeoutSeconds) + "s");
    int secs;
    UI::prompt("New timeout (seconds, >= 1)");
    std::cin >> secs;
    if (secs < 1) { UI::warn("Must be >= 1."); return; }

    nr.timeoutSeconds = secs;
    dataManager.updateNode(nr);

    std::string cmd = "ADMIN_SET " + std::to_string(nodeID)
                    + " TIMEOUT " + std::to_string(secs);
    bool live = sendAdminCmd(cmd);

    UI::ok("Timeout window for Node " + std::to_string(nodeID)
           + " set to " + std::to_string(secs) + "s.");
    if (live)
        UI::info("  Change applied live on server.");
    Logger::log(LOG_OPERATIONAL,
        "[ADMIN:" + adminUser + "] Set timeout Node "
        + std::to_string(nodeID) + " -> " + std::to_string(secs) + "s");
}

// ── Log viewers ────────────────────────────────────────────────
static void viewTelemetryLog() {
    UI::header("TELEMETRY LOG");
    std::ifstream log(TELEMETRY_FILE);
    if (!log) { UI::info("No telemetry records found."); return; }
    std::string line; int count = 0;
    while (std::getline(log, line)) { std::cout << "  " << line << "\n"; count++; }
    log.close();
    std::cout << "\n"; UI::divider('-');
    UI::info("Total entries: " + std::to_string(count));
}

static void viewSessionLog() {
    UI::header("SESSION LOG");
    std::ifstream log(SESSION_FILE);
    if (!log) { UI::info("No session records found."); return; }
    std::string line; int count = 0;
    while (std::getline(log, line)) { std::cout << "  " << line << "\n"; count++; }
    log.close();
    std::cout << "\n"; UI::divider('-');
    UI::info("Total sessions: " + std::to_string(count));
}

static void viewRoutingPolicy() {
    UI::header("ROUTING POLICY LOG");
    std::ifstream f(ROUTING_FILE);
    if (!f) { UI::info("No routing policies recorded."); return; }
    std::string line; int count = 0;
    while (std::getline(f, line)) { std::cout << "  " << line << "\n"; count++; }
    f.close();
    std::cout << "\n";
    UI::info("Total policy entries: " + std::to_string(count));
}

// ══════════════════════════════════════════════════════════════
//  main
// ══════════════════════════════════════════════════════════════
int main() {

    system("mkdir -p storage");
    Logger::setVerbosity(LOG_TRACE);
    AuthenticationManager::ensureDefaultAdmin();
    printBanner();

    // ── Admin login ────────────────────────────────────────────
    UI::subHeader("ADMINISTRATOR LOGIN");
    std::string username, password;
    UI::prompt("Username"); std::cin >> username;
    UI::prompt("Password"); std::cin >> password;
    std::cout << "\n";

    AuthenticationManager auth;
    AdminRecord admin = auth.getAdmin(username, password);
    if (!admin.valid) {
        UI::err("Authentication failed. Invalid credentials.");
        Logger::log(LOG_ADVISORY,
            "[ADMIN] Failed login attempt: " + username);
        return 1;
    }
    UI::ok("Welcome, Administrator  [" + admin.username + "]");
    Logger::log(LOG_OPERATIONAL,
        "[ADMIN:" + admin.username + "] Logged in.");

    // ── Admin control loop ─────────────────────────────────────
    while (true) {

        printMenu(admin.username);

        int choice;
        if (!(std::cin >> choice)) break;
        std::cout << "\n";

        switch (choice) {

        case 1:  adminSetNodeState(AVAILABLE, admin.username);      break;
        case 2:  adminSetNodeState(BUSY,      admin.username);      break;
        case 3:  adminSetNodeRedirectTarget(admin.username);        break;
        case 4:  adminSetNodePolicy(admin.username);                break;
        case 5:  adminSendMessage(admin.username);                  break;
        case 6:  dataManager.showNodes();                           break;
        case 7:  registerNode(admin.username);                      break;
        case 8:  deregisterNode(admin.username);                    break;
        case 9:  blockNode(admin.username);                         break;
        case 10: unblockNode(admin.username);                       break;
        case 11: dataManager.showBlocked();                         break;
        case 12: viewTelemetryLog();                                break;
        case 13: viewSessionLog();                                  break;
        case 14: viewRoutingPolicy();                               break;
        case 15: adminSetNodeTimeout(admin.username);               break;

        case 0:
            Logger::log(LOG_OPERATIONAL,
                "[ADMIN:" + admin.username + "] Logged out.");
            goto done;

        default:
            UI::warn("Unknown option. Enter a number from the menu.");
        }
    }

done:
    showSummary(admin.username);
    return 0;
}
