# CNR camera ISAPI test log

**Camera:** Hikvision iDS-TCW403-BI/GK at 192.168.1.66 (projector test bench)
**Test PC:** KELVIN, 192.168.1.187
**Dates:** 19-20 Nov 2026
**Program:** Application_All_Cosmos (menu.exe)

All times are PC time unless marked *camera time*. The camera clock runs about 10 minutes behind the PC.

---

## 1. Summary

| Question | Answer |
|---|---|
| Does ISAPI return the correct container number? | **Yes.** 26 of 26 readings were exactly right and all pass the ISO 6346 check digit. No wrong numbers. |
| Does ISAPI return the correct size/type code? | **Yes when filled** (9 of 26 readings, all correct). Empty in the other 17. |
| Ask-the-camera method (`GET /ISAPI/Traffic/MNPR/channels/1`, used by the program's Trigger CNR button) | **Works.** Returns the number while the container is in the zone, blank otherwise. |
| Event stream (`GET /ISAPI/Event/notification/alertStream`) | **Works.** Delivers every detection immediately. |
| ISAPI Listening push (camera sends to the PC by itself) | **Not working.** About 20 minutes of listening while containers were being recognised: 0 connections. |
| How often does the camera read a container? | **Not measured fairly yet.** 100% on the original bench video, 4/14 on the new realistic video; the projector's colour stripes are the likely cause. |

## 2. Equipment

| Item | Camera under test (192.168.1.66) | Second CNR (192.168.3.192), not touched, version read only |
|---|---|---|
| Model | iDS-TCW403-BI/GK | iDS-TCW403-BI/GK |
| Firmware | V5.1.660 build 251210 | V5.1.660 build 251210 |
| Encoder (DSP) | V2.1 build 250814 | V2.1 build 250814 |
| Web interface | V5.1.6.77528 build 251210 | (not read, needs login) |
| Boot / hardware | V1.3.4 (100316) / 0xbe4800 | (not read, needs login) |
| Serial | iDS-TCW403-BI/GK 20251206AIGL8151109 | iDS-TCW403-BI/GK 20250926AIGG4697460 |
| MAC | 08:3b:c1:9f:65:97 | 0c-75-d2-a1-25-9e |
| Network | 192.168.1.66 /23, gw 192.168.1.112 | 192.168.3.192 /24, gw 192.168.3.1 |

The second CNR was read only with SADP discovery (no login, no ISAPI), as requested.

**Bench setup:** the camera faces a projector screen showing a video of containers passing right to left. The projector is driven by a different PC.

## 3. Reference documents checked

| Document | Content | Camera vs document |
|---|---|---|
| 配置说明.docx (Hikvision CNR guide, same model) | Firmware V5.1.660 251210; Capture > Advanced OCRTriggerMode = 1; trigger line on the side the truck drives towards; read result with GET /ISAPI/Traffic/MNPR/channels/1 | All match. Guide describes the ask-the-camera method only, not push. |
| How to receive alarm events via listening mode-20241122.docx (Hikvision, written for TCG plate cameras) | Network > Data Connection > ISAPI Listening: IP, port, URL; GET then PUT /ISAPI/Event/notification/httpHosts/1 | All set exactly as shown. Document errors to fix before sharing: title typo "receice"; text says port 8090 but the example configures 8091; covers plates only. |

## 4. Timeline

### 19 Nov 2026
1. Found the program's two camera paths in code: push listener ([NVIEW.CPP](../NVIEW.CPP) `OnCreateTCPServer`, ports from `weighbridge.ANPR_PORT` / `ANPR_PORT2`) and Trigger CNR / LPR button ([SECURITY.CPP](../SECURITY.CPP) `ProcessCameraRequest`). The Hikvision SDK alarm path is disabled (`CMenuApp::SetAlarmChannel` returns 0).
2. Scanned the LAN: traffic cameras at 192.168.1.66 (CNR, iDS-TCW403-BI/GK) and 192.168.1.104 (LPR, DS-TCG227-A). Logins: .66 `abcd2468`, .104 `aaaa1111`.
3. First manual reads returned blank. Cause: the camera's detection zone covered the bottom 3/4 of the picture and the trigger line was horizontal, while the container passes across the top third.
4. Changed the zone and trigger line (section 5). The camera then detected every pass at confidence 1000 (*camera time* 11:24-11:26).
5. Found the camera's push target was 192.168.1.117:8071 `/lpr`, a PC that was offline. Repointed it to this PC, 192.168.1.187:8071.
6. Push tests while containers passed: 60 s, 40 s, 40 s (after toggling enabled off/on), 60 s, 75 s, 90 s: **0 connections**. Windows Firewall off; camera and PC on the same subnet.
7. Read both Hikvision documents and checked the web interface: ISAPI Listening enabled and marked as the active connection.
8. Tried Position = Left with the trigger line on the left (per the CNR guide): detection stopped completely on the bench. Reverted to Position = Back with the line in the middle.
9. Test A: Multi-Way Upload switched (needs reboot) then rebooted; listened 50 s + 210 s: 0 connections. Restored and rebooted.
10. Test B: OCRTriggerMode 1 to 0; listened 50 s: 0 connections. Restored to 1.
11. Asked the camera every ~1.5 s for 25 polls (12:09-12:10): 3 correct readings, blank otherwise. A 90 s run at 12:18 with polling saw 8 containers recognised and 0 pushes.

### 20 Nov 2026
12. Built the version reader (SADP) and the packet-capture script (no camera contact). Read the second CNR's version: same firmware as .66.
13. Retried ISAPI Listening via the camera's own web interface. Every Network, Capture and Event page matches the documents. Only remaining difference from the listening guide: "Upload Binary Image" was off. Turned it on and listened 8 minutes (09:44-09:52) with containers passing: **0 connections**. Turned it back off.
14. Made a realistic synthetic test video (12 trucks, 14 containers, known numbers) and played it on the projector. The camera read 4/14, all correct. Only blue containers were read (section 6.3).
15. Tried a longer camera shutter (2000 to 16667 microseconds) and lower gain to remove the projector's colour stripes. No improvement; restored.

## 5. Camera settings: original vs now (192.168.1.66)

| Setting | Original (before 19 Nov) | Now | Notes |
|---|---|---|---|
| Container detection zone | x 0.122-0.764, y 0.261-0.965 | **x 0.10-0.86, y 0.02-0.45** | Changed: needed for the projector bench. Must be set again at the real gate. |
| Trigger line | (0.706, 0.586) to (0.44, 0.589), horizontal | **vertical at x = 0.48, y 0.04-0.42** | Changed, same reason. |
| Position (Capture > Application Mode) | Back | Back | Left was tried and reverted (stopped detection on the bench). |
| ISAPI Listening target | 192.168.1.117 : 8071 `/lpr` | **192.168.1.187 : 8071 `/lpr`** | Changed at your request. Set back to the weighbridge PC when testing there. |
| Enable Multi-Way Upload | ticked (`multiUploadDisable` = true) | same | Tested the other way, restored. |
| OCRTriggerMode | 1 | 1 | Tested 0, restored. |
| CNRTransMode | 0 | 0 | Not changed. |
| Upload Binary Image | off | off | Tested on, restored. |
| Shutter / Gain | 2000 us / 50 | 2000 us / 50 | Tested 16667 us / 10, restored. |
| Reboots | | 3 on 19 Nov | |

LPR camera 192.168.1.104 and the second CNR 192.168.3.192: **no settings changed**.

## 6. Results

### 6.1 Every container reading returned through ISAPI (camera time)

| Time | Source | Container | Confidence | Size/type |
|---|---|---|---|---|
| 19 Nov 11:24:31 | event stream | TSTU7302649 | 1000 | - |
| 19 Nov 11:24:31 | event stream | TSTU7302649 | 1000 | 42G1 |
| 19 Nov 11:24:45 | event stream | TSTU4829153 | 1000 | - |
| 19 Nov 11:24:55 | event stream | TSTU7302649 | 1000 | - |
| 19 Nov 11:25:09 | event stream | TSTU4829153 | 1000 | 22G1 |
| 19 Nov 11:25:18 | event stream | TSTU7302649 | 1000 | - |
| 19 Nov 11:25:32 | event stream | TSTU4829153 | 1000 | - |
| 19 Nov 11:25:42 | event stream | TSTU7302649 | 1000 | - |
| 19 Nov 11:25:56 | event stream | TSTU4829153 | 1000 | - |
| 19 Nov 11:26:05 | event stream | TSTU7302649 | 1000 | 42G1 |
| 19 Nov 11:26:20 | event stream | TSTU4829153 | 1000 | - |
| 19 Nov 11:26:29 | event stream | TSTU7302649 | 1000 | - |
| 19 Nov 11:30:49 | event stream | TSTU7302649 | 1000 | 42G1 |
| 19 Nov 11:31:03 | event stream | TSTU4829153 | 1000 | - |
| 19 Nov 11:31:13 | event stream | TSTU7302649 | 1000 | - |
| 19 Nov 11:49:34 | event stream | TSTU4829153 | 1000 | - |
| 19 Nov 11:49:44 | event stream | TSTU7302649 | 1000 | - |
| 19 Nov 11:49:58 | event stream | TSTU4829153 | 1000 | - |
| 19 Nov 11:50:07 | event stream | TSTU7302649 | 1000 | - |
| 19 Nov 11:59:25 | ask camera (MNPR) | TSTU4829153 | 100 | - |
| 19 Nov 11:59:34 | ask camera (MNPR) | TSTU7302649 | 100 | 42G1 |
| 19 Nov 11:59:48 | ask camera (MNPR) | TSTU4829153 | 100 | - |
| 20 Nov 10:09:22 | event stream | PLMU8410538 | 1000 | 42G1 |
| 20 Nov 10:09:44 | event stream | BNVU4176834 | 1000 | 22G1 |
| 20 Nov 10:10:16 | event stream | LKJU9547903 | 1000 | 22G1 |
| 20 Nov 10:11:12 | event stream | TSTU4649737 | 1000 | 22G1 |

**26/26 correct, 26/26 pass the check digit, 0 wrong.** Size/type codes, where filled, all match what was on screen (9/9). Note the duplicate at 11:24:31: the camera can report the same container twice.

Only readings saved to file are listed. Other checks during the session (e.g. 12 detections in 2 minutes at 11:24-11:26 PC time, 8 recognitions in the 12:18 run) showed the same numbers.

### 6.2 What ISAPI returns when it cannot read

`containerMainNum` and `containerSubNum` empty, `containerNumConfidence` = 0, `licensePlate` = `unknown`. The program ignores this ([MENU.CPP](../MENU.CPP) `ProcessAnprXml` needs both container parts), so a failed read never becomes a wrong number.

### 6.3 Synthetic video run (20 Nov, 10:09-10:12 camera time)

| Truck | Container | Condition | Read |
|---|---|---|---|
| 1 | TSTU4649737 | clean 20 ft, blue | yes |
| 2 | DMNU5443531 | 40 ft light dirt, red | no |
| 3 | KLVU0087440 / ABCU2284139 | 2 x 20 ft, green / grey | no / no |
| 4 | XYZU1741523 | 40 ft high cube, white, dark text | no |
| 5 | QRSU5698867 | heavy dirt, teal | no |
| 6 | MNOU1110007 | faded, orange | no |
| 7 | HJKU1295994 | night IR, grey | no |
| 8 | PLMU8410538 | fast 14 km/h, navy | yes |
| 9 | WERU0813440 | angled view, yellow | no |
| 10 | GHTU9285823 / BNVU4176834 | 2 x 20 ft angled, red / blue | no / yes |
| 11 | CVBU1001275 | rusty, dirty, faded, brown | no |
| 12 | LKJU9547903 | slow 3 km/h, blue | yes |

Every container passed the camera at least once during the recording (checked against the video timeline). **4/14 read, all correct, and all four are blue.** Clean non-blue containers failed as well, so the projector's colour stripes, not the conditions being tested, are the likely cause. The read rate needs a retest on a TV/monitor or at the gate.

### 6.4 ISAPI Listening push

| Attempt | Listening time | Connections from camera |
|---|---|---|
| Settings exactly as both documents | about 5 min across several runs | 0 |
| After toggling enabled off/on | 40 s | 0 |
| Multi-Way Upload changed + reboot | 260 s | 0 |
| OCRTriggerMode 0 | 50 s | 0 |
| Final 90 s run, with polling proving 8 recognitions | 90 s | 0 |
| Upload Binary Image on (via web interface) | 8 min | 0 |

Not yet done: a packet capture with admin rights to tell "camera never tries" from "something on the PC drops it". Script ready: [tools/hikvision-listen-test/Run-Capture.bat](../tools/hikvision-listen-test/Run-Capture.bat).

## 7. Program findings (Application_All_Cosmos)

1. **Trigger CNR button works with this camera.** [SECURITY.CPP](../SECURITY.CPP) `ProcessCameraRequest` sends the same MNPR request that returned correct numbers. It always uses port 80 (`INTERNET_DEFAULT_HTTP_PORT`), not the camera table's PORT field.
2. **The camera puts the container number in `licensePlate` too** (e.g. `TSTU730264942G1`, number plus size code). Harmless for Trigger CNR, which uses the container fields. Must not be used as a truck plate if this camera ever serves LPR.
3. **Push listener issues** ([tcpServer.cpp](../tcpServer.cpp), [NVIEW.CPP](../NVIEW.CPP)). These matter once a push arrives:
   - `ReceiveData` does `data = buffer`, which stops at the first zero byte, so picture data is cut. The XML with the number comes first and survives.
   - `ServerThreadFunc` then calls `WriteFile(hFile, data, len, ...)` with the received byte count, which can be longer than the cut string: it reads past the string.
   - No `HTTP/1.1 200 OK` is sent back, so the camera may wait, retry or send duplicates.
4. **Hikvision SDK alarm path is off** (`CMenuApp::SetAlarmChannel` returns 0), so the push listener is the only automatic path in the program today.
5. **Camera clock is about 10 minutes slow.** Event times cannot be matched to tickets until NTP or time is set.

## 8. Open items

| # | Item | Suggested next step |
|---|---|---|
| 1 | ISAPI Listening never connects | Run the packet capture as admin on KELVIN (`Run-Capture.bat -CameraIP 192.168.1.66 -Port 8071 -Minutes 3`). If "never tried", ask Hikvision: *Does iDS-TCW403-BI/GK V5.1.660 build 251210 send container-recognition (boxNumDetection) results through ISAPI Listening?* |
| 2 | Read rate unknown | Replay `C:\Users\KELVIN\Videos\CNR-test\cnr_test_video.mp4` on a TV/monitor instead of the projector, or test at the gate. |
| 3 | Zone, trigger line and Position are bench values | Set them at the gate. Re-test Position Left/Right with real side-view traffic. |
| 4 | Choose the automatic method for the program | Options proven to work: event stream (program connects to the camera) or polling MNPR while a truck is on the bridge. Push only if item 1 is resolved. |
| 5 | Push listener bugs (section 7.3) | Fix before relying on push. |
| 6 | Camera clock | Set NTP/time on the camera. |
| 7 | Listening target | Point back at the weighbridge PC (originally 192.168.1.117) after testing. |

## 9. Files produced

| File | Purpose |
|---|---|
| [tools/hikvision-listen-test/Get-HikvisionVersion.ps1](../tools/hikvision-listen-test/Get-HikvisionVersion.ps1) + `Run-GetVersion.bat` | Read model/firmware via SADP (no login, no ISAPI) |
| [tools/hikvision-listen-test/Capture-CameraTraffic.ps1](../tools/hikvision-listen-test/Capture-CameraTraffic.ps1) + `Run-Capture.bat` | Packet capture of camera traffic (admin, no camera contact) |
| `C:\Users\KELVIN\Videos\CNR-test\` | Test video, `ground_truth.csv`, `preview.jpg` |
| `C:\Users\KELVIN\Videos\CNR-test\evidence\captures\` | Raw camera replies behind every reading in section 6.1 (event stream `*.bin`, MNPR `m*.bin`) |
| `C:\Users\KELVIN\Videos\CNR-test\evidence\camera_settings_backup\` | Camera settings as found on 19 Nov (`boxNum_original.json`, `httpHost1_original.xml`, `shutter_original.xml` ...), for restoring |
| `C:\Users\KELVIN\Videos\CNR-test\evidence\screenshots\` | Camera web pages (ISAPI Listening, Arm Upload, Advanced, Application Mode) and bench snapshots |
