# AllcosmosSystem weighbridge integration

The weighbridge app reports every weighing to the AllcosmosSystem website through four APIs.
The source spec is James Toh's "AllcosmosSystem – Weighbridge Integration Guide" and Postman
collection (email of 2026-11-26; DO Time In / Time Out updated 2026-12-04, guide 3.3 / 4.4 / 4.5 / 5.3). That guide is the authority: this app implements exactly what
those four APIs offer and nothing more (no cancel, no units other than KG/MT).

## What is sent, and when

| Weighing | Moment in the app | API | Body |
|---|---|---|---|
| Receiving, 1st weigh | `CSecurity::OnFirstWt()` after `AddNew()` on FIRST (IT1.CPP) | `POST /api/ticketin` | `ref_no`, `ticket_no`, `lorry_no`, `date_in` |
| Receiving, 2nd weigh | `CSecurity::OnSecond()` after the ticket is saved to WB and the lines moved (IT2.CPP) | `POST /api/ticketout` | `ticket_no`, `date_out`, `received_qty`, `weighbridge_qty`, `supplier_delivery_qty`, `bin_location`, `lot_no` |
| Despatch, 1st weigh | as receiving, FIRST with `[Print Counter]` = 2 | `POST /api/dotimein` | `despatch_ticket_no`, `do_no`, `item_code`, `date_in` |
| Despatch, 2nd weigh | as receiving, saved to DESPATCH | `POST /api/dotimeout` | `despatch_ticket_no`, `do_no`, `item_code`, `date_out`, `actual_weight`, `actual_unit` |

The weighing is always saved first. The call comes after it and never stops the lorry.

### Field mapping

| API field | Source |
|---|---|
| `ref_no` / `do_no` | `API_REF_NO`, picked or typed on the 1st-weigh screen ("AllCosmos Ref No." / "AllCosmos DO No.") |
| `despatch_ticket_no` / `item_code` | `API_DESP_TICKET` / `API_ITEM_CODE` (sql/007), saved with the DO when the operator picks a line. A DO typed by hand gets them from `V_ACS_DESPATCH_DO` only when that DO has exactly one open line; otherwise the ticket is flagged N and the operator picks the line with Resend |
| `ticket_no` | `TICKET` (K… receiving) |
| `lorry_no` | `LORRY` |
| `date_in` / `date_out` | `TIMEIN` / `TIMEOUT`, read with `CONVERT(varchar(19), …, 120)` → `yyyy-MM-dd HH:mm:ss` |
| `received_qty` | Nett weight after wastage, `compute_weight()` `m[11]` (the app's "theoretical weight") |
| `weighbridge_qty` | \|2nd weight − 1st weight\|, `m[5]` − `m[2]` (prime-mover adjusted, before wastage) |
| `supplier_delivery_qty` | Supplier Wt `SWT` (`m[0]`) |
| (all three receiving quantities) | kg divided by the PO unit: KG ÷ 1, MT ÷ 1000. Any other unit: not sent, ticket flagged N |
| `actual_weight` / `actual_unit` | Nett kg `m[11]` ÷ 1000 / `"MT"`. The website's Unit master has no KG (UAT: BTL, EA, LITRE, MT, PACK, PC), so a `"KG"` line is refused. |
| `bin_location` | `API_BIN` (sql/005): picked or typed on the receiving 1st-weigh screen, can be changed at the 2nd weigh (max 15, required), from the `ACS_BIN_LOCATION` list support fills per site. Sent only when not blank. The website has no bin master (its "Location" is the Site), so the list is local until the website syncs CSL bins. `BIN` stays the prime-mover yard bin. |
| `lot_no` | `API_LOT_NO` (sql/008, "Lot No." on both weigh screens). Receiving: filled with the 1st-weigh date `yyyyMMdd` (`TIMEIN`), can be changed (max 20), required. Sent when not blank. `LOTNO` stays the operator's Supplier Lot No. and is not sent. |

The PO unit (`API_UNIT`) comes with the Ref No from the pick list. If the Ref No was typed, the
unit is looked up in `V_ACS_RECEIVING_REF` at Ticket Out.

### Success and failure

Only `isSuccess` in the reply counts. The site answers HTTP 200 even for errors and for a wrong
password (checked against UAT on 2026-11-26), so the app sends the `Authorization: Basic` header
itself.

- Accepted: `API_IN_OK` / `API_OUT_OK` = `Y`.
- Rejected, no answer, blank Ref No or unknown unit: the flag is `N`, the website's message is
  shown once and written to the `status<yymmdd>.trc` log (`log_proceeding`).
- Ticket Out / DO Time Out first re-sends the 1st weigh if it was not accepted.
- GRN and Confirm DO to CSL are the website's job. Their result is in the message text only; the
  weighbridge does nothing about it (guide section 4.3 / 4.5).

### Resend

**Utility > 39 AllCosmos Resend Pending Tickets** resends one ticket at a time:

1. A list shows every ticket flagged `N` (FIRST = still in the yard, WB / DESPATCH = completed),
   newest first, with its Ref No / DO No and both flags. The operator picks one.
2. While that ticket's 1st weigh is not accepted, the app shows the Ref No / DO No it holds and
   asks "Pick a different one from the AllCosmos list?". Yes opens the same pick list as the "..."
   button; the chosen number replaces the old one on the ticket. No keeps it.
3. The ticket is sent again: Ticket In / DO Time In for a ticket still in the yard, otherwise Ticket
   Out / DO Time Out (which first re-sends the 1st weigh if needed). "Ticket … accepted by
   AllCosmos." on success; otherwise the website's message, and the ticket stays in the list.

The website accepts a resend until the GRN / Confirm DO is Posted (guide 4.1).

**On the ticket screens** (menu 11 Receiving, 12 Despatch, 16 First Weighing) a status box right of
Container / Trailer shows one item per line: receiving Ref No, then editable Bin Location (with "...") and Lot No boxes with their own **Save**; despatch DO No,
Item, Despatch Ticket; then "1st Weight:" and "2nd Weight:" with "Sent to AllCosmos OK", "FAILED,
please press Resend" or "Not sent yet". The **Resend to AllCosmos** button for that ticket is under
"Save complete ticket". It works like step 2-3 above, and also:

- **Save** next to Lot No (receiving tickets, menu 11 and 16) writes the two boxes (both required) to the saved ticket (`API_LOT_NO`, `API_BIN`). A lorry still in the yard: they go with the 2nd weigh. A completed ticket asks "Send the ticket to AllCosmos again now, so the GRN gets them?" and resends on Yes (`AcsSaveLotBin`).
- An already accepted ticket asks "Send it again?" first (e.g. after correcting a weight). If the
  website then refuses (for example the GRN is already Posted), the ticket stays marked accepted.
- A receiving ticket with a blank bin offers the bin pick list before sending.
- Success shows the website's full reply, so the operator also sees the GRN / Confirm DO result.

## Lot No. and Bin Location (receiving)

CSL needs both for the GRN (users' request, 2026-12-10), so the operator keys them at the 1st weigh:

- **Lot No.** (`API_LOT_NO`) is filled with the 1st-weigh date as `yyyyMMdd` (ticket in on
  10/12/2026 = `20261210`) and can be changed. **Bin Location** is picked with "..." or typed.
- **Supplier Lot No.** (`LOTNO`) is a separate box on both weigh screens and the ticket screens,
  typed as before, optional, not sent.
- Both are required: Save stops with "Lot No. is required for receiving: CSL cannot make the GRN
  without it." (or "Bin Location ...") and puts the cursor in the blank box.
- The 2nd-weigh screen shows both again (editable, still required) next to the read-only Ref No.
  A lorry weighed in before this version gets its 1st-weigh date as Lot No.
- Despatch: no Lot No. / Bin required (despatch data comes from ROSS); the Bin box is hidden.
- Only when the link is on (`profile.API_URL` set, sql/002 run); Lot No. needs sql/008, Bin sql/005.
  The ticket screens' status box shows both ("Bin Location: …", "Lot No: …").

## Set-up

1. Run `sql/001`–`003` (columns, log tables). Run `sql/004` once the website tables are synced
   into the database (the sync is not part of this app). Details: `sql/README.md`.
2. Enter the API URL (base URL only), API User and Password on **Utility > 35 Company Profile**, group
   *AllcosmosSystem website link* (edit, then Save). The group shows only after `sql/001` has run. The values
   live in `profile.API_URL`, `API_USER`, `API_PASSWORD`, so SQL works too (`sql/README.md`). A blank URL turns
   the integration off. Restart the app after a change. UAT: `https://allcosmos.domainsb.com.my/`. Production: to be given.
3. Until `sql/004` exists, the "…" button says the list is not available; the operator types the
   Ref No / DO No.
4. The pick lists leave out lines already on a lorry in the yard (`FIRST`: the Ref No, or for
   despatch the Despatch Ticket + DO No + Item). The DO list has one row per Despatch Ticket +
   DO No + Item, since one DO can carry several items and each item is weighed on its own. It
   shows only Delivery Date = today (James's query). The 1st-weigh screen shows the picked Item
   and Despatch Ticket next to the DO No; the 2nd-weigh screen shows "DO No / Item".
5. Run `sql/005`, then enter the site's CSL bin codes in **Table > 29 More Master Setup > 294 Set
   AllCosmos Bin Location** (code max 15 + description). Until `API_BIN` exists the weigh
   screens hide the bin box.
6. Run `sql/007` (Despatch Ticket + Item on FIRST/WB/DESPATCH) and run `sql/004` again (new DO
   list) **before** installing the `menu.exe` of 2026-12-04: its DO list reads `ITEM_CODE` from the
   new view. The website has refused a DO Time In / Time Out without `despatch_ticket_no` and
   `item_code` since 2026-12-04, so older exes can no longer send them.

`sql/900_TEST_ONLY_load_website_test_data.sql` creates the 11 website tables with test rows so that
`sql/004` and the pick lists can be tried before the real sync exists. **Test databases only.**
Drop those tables (block at the end of the script) before the real sync is installed.

## Audit trail

`AcsApiRequestLog` (one row before each call: ticket, endpoint, URL, JSON) and
`AcsApiResponseLog` (one row after: HTTP status, isSuccess, message, raw body). The password is
never logged.

```sql
select q.TICKET_NO, q.ENDPOINT, q.REQUEST_TS, s.IS_SUCCESS, s.MESSAGE
from AcsApiRequestLog q left join AcsApiResponseLog s on s.REQUEST_PKKEY = q.PKKEY
order by q.PKKEY desc
```

## Testing

- UAT data: create it yourself on the website's **API Demo** page (guide section 5): a new PO
  (`WB-PO-0001`…), Raw Material Planning / Import Schedule & Costing, a Despatch Ticket
  (`WB-DT-0001`…) and a Daily Delivery Planning dated today.
- Run the guide's test list (section 5.6), receiving 1–9 and despatch 1–5, through the real
  weighing screens. Check the website pages in guide 5.4 and the two log tables.
- GRN / Confirm DO failures in UAT are normal (the test data does not exist in CSL).

## Test results (UAT, 2026-11-26)

Run against UAT from the Debug build on test database `allcosmos suasa` (torry), with the
`sql/900` test tables. Every call was accepted by the website (`isSuccess: true`); screen
recordings with the website pages after each call are in the handoff folder (`video\`).

| # | Case | Ticket | Result |
|---|---|---|---|
| 1 | Ticket In, Ref No picked with "..." | S000164716 (ACST301) | Accepted; Raw Material Planning WB-PO-0002 line 1 got ticket, lorry, Time In |
| 2 | Ticket Out | S000164716 | Accepted; 30 / 30.04 / 29.98 MT and Time Out on the line |
| 3 | DO Time In, DO picked with "..." | C000002406 (CCH4092), DO 900260001 | Accepted; lorry in the Lorry Que (Filling) |
| 4 | DO Time Out | C000002406 | Accepted; Actual Quantity 20.020 MT, Lorry Que Completed |
| 5 | Ticket In with a typed, wrong Ref No, then Resend with the right one, then Ticket Out | S000164717 (ACST302) | 1st call refused ("Ref No … is not in Raw Material Planning or Import Schedule & Costing"), ticket saved with `API_IN_OK = N`; resend with WB-PO-0002-RM-RPH26-2 accepted; Ticket Out accepted (28.12 / 28.12 / 28 MT) |

Findings:

- **CSL GRN needs `bin_location`.** Every Ticket Out reply ends with "Posting the GRN to CSL failed:
  CSL answered HTTP 400. Bin Location can't be blank". The guide calls the field optional;
  production GRNs will fail the same way. Done (2026-11-27): Bin Location on the 2nd-weigh screen,
  sent as `bin_location` (sql/005). Tested: S000164715 (ACST202) sent `"bin_location":"BIN-TEST"`;
  CSL no longer asked for a bin and failed on the test supplier instead ("Vendor number not
  exist/not active status").
- **CSL Confirm DO** needs a numeric DO No (max 9 digits). With numeric DO 900260001 it still
  failed in UAT: "CSL answered HTTP 503. Service unavailable - failed to process the request Invalid
  division" (shown on the Daily Delivery Planning page). Test-data issue on CSL's side; the
  weighbridge call itself was accepted.
- Lorry plates are stored without spaces (CCH 4092 → CCH4092), but the 2nd-weigh search uses the
  typed text: typing "CCH 4092" opens a new 1st weigh. Existing behaviour, not from this change.
- Supervisor approval (`CLogerr`, LOGERR.CPP) compares the typed password with `user.ACCESS` as
  plain text, so a normal login password is refused there. Existing behaviour.
- Ticket Out / DO Time Out is sent after the ticket print returns (IT2.CPP). If the Crystal job
  cannot open (missing `.rpt`, no Crystal runtime), wlib32's hidden print dialog never closes, the
  screen stays on "Proceeding..." and the call is not sent (seen on a test PC without Crystal).
  Normal sites with Crystal are not affected; Resend covers a ticket left unsent.
- The website's API Demo page has an API login written in its page source - reported to James.

## Test results (UAT, 2026-12-04): Despatch Ticket + DO No + Item

New UAT data: Despatch Ticket `WB-DT-1204A` with DO `900261204` on two items (FG000000ERPST50 and
RM-MOP60E), and `WB-DT-1204B` with the same DO No on FG000000ERPST50; Daily Delivery Planning 15
and 16, dated today. Receiving regression: PO `WB-PO-1204`, Ref No `WB-PO-1204-RM-MOP60E-1`.
Debug build on `allcosmos suasa` (torry), after sql/007 and sql/004.

| # | Case | Ticket | Result |
|---|---|---|---|
| 1 | DO list | - | 3 rows for DO 900261204 (one per ticket + item); a line already in the yard is left out |
| 2 | DO Time In, line picked (A / FG) | C000002410 (WA8328) | Accepted, "(1 line)"; ticket holds DO, item, ticket |
| 3 | DO Time In, other item of the same DO (A / RM) | C000002411 (ACST412) | Accepted, only that line |
| 4 | DO typed by hand (3 open lines) | C000002412 (CCH4092) | Not sent; message "has 3 open lines ... Pick the line from the list"; ticket saved, flag N |
| 5 | Resend of #4, line picked (B / FG) | C000002412 | Accepted; only ticket WB-DT-1204B updated (same DO No on two tickets) |
| 6 | DO Time Out A / FG, 20.02 MT | C000002410 | Accepted; no Confirm DO yet (A still has a line open) |
| 7 | DO Time Out A / RM, 10.01 MT | C000002411 | Accepted; Confirm DO for A run by the website (CSL refused the test ticket name: "Ticket too long (max 10)") |
| 8 | DO Time Out B / FG, 15.05 MT | C000002412 | Accepted; Confirm DO for B run |
| 9 | Website check | DDP 15 / 16 | Each line has its own Time In / Out and Actual Quantity (20.020 / 10.010 / 15.050 MT) |
| 10 | Receiving regression: Ticket In + Ticket Out with bin | S000164724 (ACST413) | Both accepted; PO unit MT captured; 30 / 30 / 29 MT, `bin_location` BIN-TEST |

Direct calls (no app): the old body with only `do_no` is refused ("despatch_ticket_no, item_code is
required"); an item not on the DO is refused and the message lists the DO's items; Time Out
without Time In is refused. CSL limits seen: Despatch Ticket max 10 characters, DO numeric max 9
digits (test data only; real CSL tickets fit).

## Not done yet

- **Bin list**: the website has no bin master (confirmed 2026-11-27), so the weighbridge keeps its
  own in `ACS_BIN_LOCATION`, maintained on menu 294.
- **The website sync** (the 11 tables `sql/004` reads) is not this app's job and does not exist
  yet; `sql/900` stands in for it on test databases only.
