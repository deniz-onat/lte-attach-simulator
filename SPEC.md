# LTE Attach Simulator: Spec

A small C++ program that walks one phone (UE) from power-on to its first IP packet against a fake network, logging every message with its layer. Purpose: learn the LTE basics for the Apple Cellular Software interview by building them, and practise C++ state machines and a ring buffer on the way.

**Timebox:** 3-4 hours. Wireshark 30 min, core flow 2 h, fault cases 1 h, extension only if time is left.

**Build:** `clang++ -std=c++20 -Wall -Wextra -O1 -g main.cpp -o sim && ./sim`. One file to start; split only when it hurts.

## 0. Warm-up: a real attach in Wireshark (30 min, no code)

- Open an LTE attach trace from the Wireshark sample captures page (S1AP / NAS-EPS captures).
- Find in it: Attach Request, Authentication Request/Response, Security Mode Command, Attach Accept, the IP address the network assigned.
- Note which fields are readable and which are ciphered after Security Mode.

## 1. The cast

| Node | Role | In the sim |
|---|---|---|
| UE + USIM | Phone and SIM card. USIM holds IMSI and secret key K | `UE` class, `Usim` struct |
| eNB | Base station. Ends the radio layers (RRC, PDCP, RLC, MAC, PHY) | merged into `Network` |
| MME | Core control plane: NAS, authentication, mobility | merged into `Network` |
| HSS | Subscriber database: holds K, makes authentication vectors | a function inside `Network` |
| SGW / PGW | Core user plane; PGW hands out the IP address | a function returning an IP |

## 2. The layers (what each one is for)

| Layer | Stratum | Job |
|---|---|---|
| NAS: EMM, ESM | Non-Access Stratum, UE <-> MME | EMM: attach, authentication, mobility. ESM: bearers (data sessions). The eNB just forwards it |
| RRC | Access Stratum (AS), UE <-> eNB | Radio connection: setup, configuration, AS security, measurements, handover |
| PDCP | AS | Ciphering, integrity (control plane), header compression, sequence numbers, in-order delivery and duplicate removal |
| RLC | AS | Segmentation and reassembly; ARQ retransmission in AM mode |
| MAC | AS | Scheduling, multiplexing logical channels, HARQ, random access |
| PHY | AS | Modulation, coding, the actual radio |

Control plane carries signalling (RRC, NAS) on SRBs; user plane carries IP packets on DRBs.

## 3. The flow to implement

Each line is one log entry: `[step] FROM -> TO  LAYER  Message (key fields)`.

**A. Find a cell** (UE alone, simulated as a function call)
1. PHY: cell search, PSS/SSS -> Physical Cell ID; read MIB (bandwidth, frame number).
2. RRC: read SIB1 (PLMN, tracking area) and SIB2 (random-access config). Select the PLMN that matches the IMSI's MCC/MNC.

**B. Random access** (MAC, then RRC)
3. UE -> eNB MAC: Msg1, random preamble.
4. eNB -> UE MAC: Msg2, Random Access Response (timing advance, uplink grant, temporary C-RNTI).
5. UE -> eNB RRC: Msg3, `RRCConnectionRequest` (UE identity, cause `mo-Signalling`).
6. eNB -> UE RRC: Msg4, `RRCConnectionSetup` (configures SRB1). UE state: RRC_IDLE -> RRC_CONNECTED.
7. UE -> eNB RRC: `RRCConnectionSetupComplete`, carrying NAS `Attach Request` + `PDN Connectivity Request` (IMSI). UE EMM state: DEREGISTERED -> REGISTERED_INITIATED; start timer T3410.

**C. Authentication: EPS-AKA** (NAS)
8. MME asks HSS for a vector: RAND, AUTN, XRES, K_ASME.
9. MME -> UE NAS: `Authentication Request` (RAND, AUTN).
10. USIM checks AUTN (proves the network knows K), computes RES and keys.
11. UE -> MME NAS: `Authentication Response` (RES). MME checks RES == XRES (proves the UE knows K). Mutual authentication done.

**D. Security**
12. MME -> UE NAS: `Security Mode Command` (algorithms). UE -> MME: `Security Mode Complete`. NAS is now integrity-protected and ciphered.
13. MME -> SGW/PGW: create session; PGW allocates the UE's IP.
14. eNB -> UE RRC: `SecurityModeCommand`; UE -> eNB: `SecurityModeComplete`. AS security on (keys from K_eNB).

**E. Bearer and attach complete**
15. eNB -> UE RRC: `RRCConnectionReconfiguration` (sets up DRB1), carrying NAS `Attach Accept` + `Activate Default EPS Bearer Context Request` (IP address, APN, GUTI). Stop T3410.
16. UE -> eNB RRC: `RRCConnectionReconfigurationComplete`.
17. UE -> MME NAS: `Attach Complete` + `Activate Default EPS Bearer Context Accept`. EMM state: REGISTERED.

**F. First IP packet**
18. UE sends one IP packet on DRB1 and logs its way down: IP -> PDCP (add SN, cipher) -> RLC (segment) -> MAC (schedule) -> PHY.

**Toy crypto (state this in the code):** not Milenage. Use `f(K, RAND) = std::hash` of the pair for RES/XRES, a different salt for the AUTN check. The point is who checks what, not the cryptography.

## 4. Design

- `enum class Layer { PHY, MAC, RRC, PDCP, NAS }` and `enum class MsgType { ... }`.
- `struct Msg { Layer layer; MsgType type; std::map<std::string, std::string> fields; };` (simple beats clever here).
- Two `std::queue<Msg>`: uplink and downlink. A loop alternates `ue.step()` and `net.step()` until the UE is REGISTERED or a step limit hits.
- UE keeps two state variables: `RrcState { IDLE, CONNECTED }` and `EmmState { DEREGISTERED, REGISTERED_INITIATED, REGISTERED }`. Handle messages with a `switch` on the message type, checking the state; an unexpected message in a state is logged and dropped, never crashes.
- Timers: a simulated clock (`int now_ms`) advanced each loop tick. T3410 = 15 s.

## 5. Fault cases (1 h; this is the debugging practice)

Add a command-line flag per case. Each must end in a defined state with a clear log, never a hang:
1. **Impostor UE** (`--impostor`): the UE knows the IMSI but not K, so it skips the AUTN check and sends a guessed RES -> RES != XRES -> MME sends `Authentication Reject` -> UE goes DEREGISTERED, no retry.
   (Not "wrong key on the SIM": a genuine USIM with a wrong K fails its own MAC check first and never computes RES. That gives `Authentication Failure (cause #20)`, the same path as case 2.)
2. **Fake network** (`--fake-network`): AUTN check fails on the UE -> UE sends `Authentication Failure (cause #20 MAC failure)`.
3. **Msg4 lost** (`--msg4-lost`): UE retries random access (cap at 3 attempts).
4. **Attach Accept never arrives** (`--no-attach-accept`): T3410 expires -> UE retries the attach (cap at 5, as the spec does).

## 6. Extension: data-path receiver (only if time is left)

An NR-style PDCP receiver: PDUs arrive with a sequence number, possibly out of order or with gaps.
- Buffer out-of-order PDUs in a fixed-size ring buffer indexed by `SN % WINDOW` (no `new` after start-up).
- Deliver in order to the upper layer; drop duplicates and anything outside the window.
- A reordering timer: if a gap is not filled in time, give up on it and deliver what follows.
- Test it with a shuffled, duplicated, gappy SN sequence and assert the delivered order.

## 7. 5G NR, the differences to know (no code)

| LTE | 5G NR |
|---|---|
| eNB | gNB |
| MME | AMF (access, mobility) + SMF (sessions) |
| SGW / PGW | UPF |
| Attach (with default bearer) | Registration, then a separate PDU Session Establishment |
| IMSI sent in clear on first attach | SUCI: IMSI (SUPI) encrypted with the network's public key |
| PDCP on top of the user plane | new SDAP layer above PDCP (QoS flows to radio bearers) |
| RRC_IDLE / CONNECTED | adds RRC_INACTIVE |

## Done when

- `./sim` prints the whole flow, one line per message, with the layer.
- The four fault cases end cleanly.
- Without notes, I can say for any log line which layer it is, which nodes it runs between, and why it exists.
- I can tell the power-on to first-IP-packet story in 3 minutes, and place Data Path, SIM, NAS and AS (the job ad's four areas) on it.

## Self-test questions

1. Why does the eNB not read NAS messages?
2. What does AUTN protect the UE against, and what does RES protect the network against?
3. Why is there both NAS security and AS security?
4. Which layer retransmits, and why are there two (HARQ in MAC, ARQ in RLC)?
5. Where would an IP packet be ciphered, and where would it be segmented?
6. What changes in 5G for the IMSI, and why?
