// AcsTicketMapping.h - builds the four AllcosmosSystem calls from a FIRST / WB / DESPATCH row.
//Notes: docs/CPP_PROGRAMMING_NOTES.md.
#pragma once

// TRUE when the API is configured and sql/002 has added API_REF_NO to this table.
BOOL AcsIsActive(DB* df);

// Despatch when the table is DESPATCH, or FIRST with [Print Counter] = 2.
BOOL AcsIsDespatch(DB* df);

// 1st weigh: ticketin / dotimein. 2nd weigh: ticketout / dotimeout. The row must be saved.
// Sets API_IN_OK / API_OUT_OK to Y or N; on failure shows the website message once.
BOOL AcsSendIn(DB* df);
BOOL AcsSendOut(DB* df);

// One pick: Ref No + PO unit (receiving) or DO No + Item + Despatch Ticket (despatch).
struct SAcsRef {
    CString sRef, sUnit, sItem, sDespTicket;
};

// Pick list from V_ACS_RECEIVING_REF / V_ACS_DESPATCH_DO.
BOOL AcsPickRefNo(BOOL bDespatch, SAcsRef& r);

// Puts the pick into the ticket buffer (unsaved row); parts not picked for sTyped are cleared.
void AcsSetRef(DB* df, const CString& sTyped, const SAcsRef& picked);

// Ref No, or "DO No / Item" for a despatch ticket.
CString AcsRefText(DB* df);

// Trimmed text of a ticket column read by name; "" when the column is missing.
CString AcsTicketText(DB* df, const char* szField);

// Shows or hides up to three controls of one AllCosmos field (0 = unused).
void AcsShowCtrls(CWnd* pDlg, BOOL bShow, UINT id1, UINT id2, UINT id3 = 0);

// TRUE when sql/005 has added API_BIN to this table.
BOOL AcsHasBin(DB* df);

// Pick list from ACS_BIN_LOCATION.
BOOL AcsPickBin(CString& sBin);

// Receiving with the link on - Lot No. (sql/008) and Bin Location (sql/005), required for the GRN.
// Shows both boxes; fills them from the ticket, a blank Lot No. with the 1st-weigh date yyyyMMdd.
// TRUE when at least one box is shown.
BOOL AcsShowLotBin(CWnd* pDlg, DB* df, int iType);
// FALSE with focus on the blank box; else writes API_LOT_NO and API_BIN to df.
BOOL AcsLotBinOk(CWnd* pDlg, DB* df, int iType);

// Menu command: the bin master screen (code + description, shared IDD_STATUS dialog).
void AcsAdminBinLocation();

// Ticket screen: returns the Ref No / DO No lines (plus Bin and Lot unless they have their own boxes);
// sFlags gets the 1st / 2nd Weight results. One item per line.
CString AcsStatusText(DB* df, BOOL bLotBinBoxes, CString& sFlags);

// Resends the current ticket (FIRST: 1st weigh, WB/DESPATCH: 2nd weigh); asks first when it was accepted.
void AcsResendTicket(DB* df, BOOL bAskIfAccepted = TRUE);

// Ticket screen "Save" next to the Lot No. / Bin boxes: writes both to the saved ticket (required),
// then offers a resend for a completed ticket.
void AcsSaveLotBin(CWnd* pDlg, DB* df);

// Menu command: pick one ticket flagged N, optionally pick a new Ref No / DO No, resend it.
void AcsResendPending();
