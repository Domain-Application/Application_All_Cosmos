// AcsTicketMapping.cpp - AllcosmosSystem Ticket In / Ticket Out / DO Time In / DO Time Out.
//Notes: docs/CPP_PROGRAMMING_NOTES.md.

#include "stdafx.h"
#include "menu.h"
#include "AcsWeighbridgeApi.h"
#include "AcsTicketMapping.h"
#include "AcsPickDlg.h"
#include "admindb.h"
#include <math.h>

#ifdef _DEBUG
#define new DEBUG_NEW
#undef THIS_FILE
static char THIS_FILE[] = __FILE__;
#endif

static CString Trimmed(const char* p)
{
    CString s = p;
    s.TrimLeft();
    s.TrimRight();
    return s;
}

static CString TicketText(DB* df, const char* szField)
{
    int fld = GetDbFieldNo(df, szField);
    return (fld > 0) ? Trimmed(df->dat[fld]) : CString("");
}

static CString SqlQuote(const CString& s)
{
    CString q = s;
    q.Replace("'", "''");
    return "'" + q + "'";
}

static CString Ticket(DB* df)
{
    return Trimmed(df->dat[TICKET]);
}

// Writes the value to the buffer and straight to the saved row; skipped when the column is missing.
static void SetTicketField(DB* df, const char* szField, const CString& sValue)
{
    int fld = GetDbFieldNo(df, szField);
    if (fld <= 0) return;
    lset(df, szField, sValue);
    lset(df->bak[fld], sValue);   // the row holds it now: no "update your data?" on close
    CString s;
    s.Format("update [%s] set [%s] = %s where TICKET = %s", df->name, szField,
        sValue.IsEmpty() ? "NULL" : (LPCTSTR)SqlQuote(sValue), (LPCTSTR)SqlQuote(Ticket(df)));
    RunSql(s);
}

// yyyy-MM-dd HH:mm:ss straight from SQL, whatever format dat[] holds.
static CString SqlDateTime(DB* df, const char* szField)
{
    CString s;
    s.Format("select convert(varchar(19), [%s], 120) from [%s] where TICKET = %s",
        szField, df->name, (LPCTSTR)SqlQuote(Ticket(df)));
    return Trimmed(SqlText(s));
}

static BOOL ObjectExists(const char* szSysTable, const char* szName)
{
    CString s;
    s.Format("select count(*) from sys.%s where name = '%s'", szSysTable, szName);
    return atoi(SqlText(s)) > 0;
}

BOOL AcsIsActive(DB* df)
{
    return IsAcsApiConfigured() && GetDbFieldNo(df, "API_REF_NO") > 0;
}

BOOL AcsIsDespatch(DB* df)
{
    if (!_stricmp(df->name, "despatch")) return TRUE;
    if (!_stricmp(df->name, "wb")) return FALSE;
    return df->lval(GetDbFieldNo(df, _szPrintCounter)) == 2;
}

CString AcsTicketText(DB* df, const char* szField)
{
    return TicketText(df, szField);
}

void AcsShowCtrls(CWnd* pDlg, BOOL bShow, UINT id1, UINT id2, UINT id3)
{
    UINT ids[3] = { id1, id2, id3 };
    for (int i = 0; i < 3; i++) {
        CWnd* w = ids[i] ? pDlg->GetDlgItem(ids[i]) : NULL;
        if (w) w->ShowWindow(bShow ? SW_SHOW : SW_HIDE);
    }
}

static CString s_sLastReply;   // website message of the last call, shown after a resend

BOOL AcsHasBin(DB* df)
{
    return AcsIsActive(df) && GetDbFieldNo(df, "API_BIN") > 0;
}

// Records the outcome on the ticket; the operator sees every failure once.
static BOOL Outcome(DB* df, const char* szFlag, const char* szWhat, BOOL bOk, const CString& sMessage, BOOL bTell = TRUE)
{
    s_sLastReply = sMessage;
    SetTicketField(df, szFlag, bOk ? "Y" : "N");
    CString msg;
    msg.Format("AllCosmos %s, ticket %s: %s", szWhat, (LPCTSTR)Ticket(df), (LPCTSTR)sMessage);
    log_proceeding(msg);
    if (!bOk && bTell) {
        AfxMessageBox(msg + "\n\nThe weighing is saved. Fix it and use Utility > AllCosmos Resend Pending Tickets.", MB_ICONWARNING);
    }
    return bOk;
}

static BOOL Post(DB* df, const char* szFlag, const char* szWhat, const char* szEndpoint, const CString& sFields)
{
    SAcsApiResult r = AcsPost(szEndpoint, Ticket(df), sFields);
    return Outcome(df, szFlag, szWhat, r.bSuccess, r.sMessage);
}

static void PutRef(DB* df, const SAcsRef& r, BOOL bToRow)
{
    const char* names[4] = { "API_REF_NO", "API_UNIT", "API_ITEM_CODE", "API_DESP_TICKET" };
    const CString* values[4] = { &r.sRef, &r.sUnit, &r.sItem, &r.sDespTicket };
    for (int i = 0; i < 4; i++) {
        if (bToRow) SetTicketField(df, names[i], *values[i]);
        else lset(df, names[i], *values[i]);
    }
}

// despatch_ticket_no / do_no / item_code. A DO typed by hand gets its Despatch Ticket + Item
// from V_ACS_DESPATCH_DO, but only when the DO has exactly one open line there.
static BOOL AddDespatchKeys(DB* df, CString& f, CString& sErr)
{
    CString sDo = TicketText(df, "API_REF_NO");
    CString sTicket = TicketText(df, "API_DESP_TICKET"), sItem = TicketText(df, "API_ITEM_CODE");
    if (sTicket.IsEmpty() || sItem.IsEmpty()) {
        CString sFrom = " from V_ACS_DESPATCH_DO where DO_NO = " + SqlQuote(sDo);
        int nLines = ObjectExists("views", "V_ACS_DESPATCH_DO") ? atoi(SqlText("select count(*)" + sFrom)) : 0;
        if (nLines != 1) {
            sErr.Format("DO No %s has %d open lines in the AllCosmos list, so its Despatch Ticket and Item are not known. Pick the line from the list.",
                (LPCTSTR)sDo, nLines);
            return FALSE;
        }
        sTicket = Trimmed(SqlText("select min(DESPATCH_TICKET)" + sFrom));
        sItem = Trimmed(SqlText("select min(ITEM_CODE)" + sFrom));
        SetTicketField(df, "API_DESP_TICKET", sTicket);
        SetTicketField(df, "API_ITEM_CODE", sItem);
    }
    AcsJsonString(f, "despatch_ticket_no", sTicket);
    AcsJsonString(f, "do_no", sDo);
    AcsJsonString(f, "item_code", sItem);
    return TRUE;
}

BOOL AcsSendIn(DB* df)
{
    if (!AcsIsActive(df)) return TRUE;
    BOOL bDespatch = AcsIsDespatch(df);
    const char* szWhat = bDespatch ? "DO Time In" : "Ticket In";
    CString sRef = TicketText(df, "API_REF_NO");
    if (sRef.IsEmpty()) {
        return Outcome(df, "API_IN_OK", szWhat, FALSE, bDespatch ? "DO No is blank." : "Ref No is blank.");
    }

    CString f, sErr;
    if (bDespatch) {
        if (!AddDespatchKeys(df, f, sErr)) return Outcome(df, "API_IN_OK", szWhat, FALSE, sErr);
        AcsJsonString(f, "date_in", SqlDateTime(df, "TIMEIN"));
        return Post(df, "API_IN_OK", szWhat, "dotimein", f);
    }
    AcsJsonString(f, "ref_no", sRef);
    AcsJsonString(f, "ticket_no", Ticket(df));
    AcsJsonString(f, "lorry_no", Trimmed(df->dat[LORRY]));
    AcsJsonString(f, "date_in", SqlDateTime(df, "TIMEIN"));
    return Post(df, "API_IN_OK", szWhat, "ticketin", f);
}

static CString LookupPoUnit(const CString& sRef)
{
    if (!ObjectExists("views", "V_ACS_RECEIVING_REF")) return "";
    return Trimmed(SqlText("select isnull(min(PO_UNIT), '') from V_ACS_RECEIVING_REF where REF_NO = " + SqlQuote(sRef)));
}

// kg per PO unit; 0 = unit this app cannot convert.
static double KgPerUnit(const CString& sUnit)
{
    if (!sUnit.CompareNoCase("KG")) return 1.0;
    if (!sUnit.CompareNoCase("MT")) return 1000.0;
    return 0.0;
}

BOOL AcsSendOut(DB* df)
{
    if (!AcsIsActive(df)) return TRUE;
    BOOL bDespatch = AcsIsDespatch(df);
    const char* szWhat = bDespatch ? "DO Time Out" : "Ticket Out";
    if (TicketText(df, "API_IN_OK") != "Y" && !AcsSendIn(df)) {
        return Outcome(df, "API_OUT_OK", szWhat, FALSE, "not sent because the 1st weigh was not accepted.", FALSE);
    }

    compute_weight(df, df->sub);    // m[2]/m[5] = 1st/2nd weight, m[11] = nett, m[0] = supplier wt (kg)
    CString f, sErr;
    if (bDespatch) {
        if (!AddDespatchKeys(df, f, sErr)) return Outcome(df, "API_OUT_OK", szWhat, FALSE, sErr);
        AcsJsonString(f, "date_out", SqlDateTime(df, "TIMEOUT"));
        AcsJsonNumber(f, "actual_weight", m[11] / 1000.0);   // MT: the website's Unit master has no KG
        AcsJsonString(f, "actual_unit", "MT");
        return Post(df, "API_OUT_OK", szWhat, "dotimeout", f);
    }

    CString sUnit = TicketText(df, "API_UNIT");
    if (sUnit.IsEmpty()) {
        sUnit = LookupPoUnit(TicketText(df, "API_REF_NO"));
        if (!sUnit.IsEmpty()) SetTicketField(df, "API_UNIT", sUnit);
    }
    double dKg = KgPerUnit(sUnit);
    if (dKg == 0.0) {
        return Outcome(df, "API_OUT_OK", szWhat, FALSE, "PO unit '" + sUnit + "' is not KG or MT; quantities cannot be converted.");
    }
    AcsJsonString(f, "ticket_no", Ticket(df));
    AcsJsonString(f, "date_out", SqlDateTime(df, "TIMEOUT"));
    AcsJsonNumber(f, "received_qty", m[11] / dKg);
    AcsJsonNumber(f, "weighbridge_qty", fabs(m[5] - m[2]) / dKg);
    AcsJsonNumber(f, "supplier_delivery_qty", m[0] / dKg);
    CString sBin = TicketText(df, "API_BIN");
    if (!sBin.IsEmpty()) AcsJsonString(f, "bin_location", sBin);
    CString sLot = TicketText(df, "API_LOT_NO");
    if (!sLot.IsEmpty()) AcsJsonString(f, "lot_no", sLot);
    return Post(df, "API_OUT_OK", szWhat, "ticketout", f);
}

BOOL AcsPickRefNo(BOOL bDespatch, SAcsRef& r)
{
    const char* szView = bDespatch ? "V_ACS_DESPATCH_DO" : "V_ACS_RECEIVING_REF";
    if (!ObjectExists("views", szView)) {
        AfxMessageBox(CString("The AllCosmos list (") + szView + ") is not available yet. Type the "
            + (bDespatch ? "DO No." : "Ref No.") + " instead.", MB_ICONINFORMATION);
        return FALSE;
    }
    // All columns as text (CAcsPickDlg shows them as they are); numbers already on a lorry in the yard are left out.
    CAcsPickDlg dlg;
    if (bDespatch) {
        dlg.m_title = "AllCosmos DO No. + Item (Delivery Date today)";
        dlg.m_sql =
            "select DO_NO [DO No], isnull(ITEM_CODE, '') [Item], DESPATCH_TICKET [Despatch Ticket], isnull(ITEM_DESCRIPTION, '') [Description],"
            " isnull(LORRY_PLATE_NO, '') [Lorry], isnull(CUSTOMER_NAME, '') [Customer], isnull(cast(WEIGHT as varchar(20)), '') [Weight],"
            " isnull(ITEM_UNIT_CODE, '') [Unit] from V_ACS_DESPATCH_DO v";
        dlg.m_sql += GetDbFieldNo(&first, "API_ITEM_CODE") > 0
            ? " where not exists (select 1 from [first] f where f.API_REF_NO = v.DO_NO and f.API_ITEM_CODE = v.ITEM_CODE and f.API_DESP_TICKET = v.DESPATCH_TICKET)"
            : " where DO_NO not in (select API_REF_NO from [first] where API_REF_NO is not null)";
        dlg.m_sql += " order by DO_NO, ITEM_CODE, DESPATCH_TICKET";
    }
    else {
        dlg.m_title = "AllCosmos Ref No. (Raw Material Planning / Import Schedule & Costing)";
        dlg.m_sql =
            "select REF_NO [Ref No], isnull(PO_UNIT, '') [PO Unit], PO_NO [PO No], isnull(VENDOR_NAME, '') [Supplier],"
            " isnull(ITEM_DESCRIPTION, '') [Item], isnull(convert(varchar(10), DELIVERY_DATE, 120), '') [Delivery Date],"
            " isnull(cast(DELIVERY_QUANTITY as varchar(20)), '') [Qty], isnull(CONTAINER_NO, '') [Container], MODULE [Module]"
            " from V_ACS_RECEIVING_REF"
            " where REF_NO not in (select API_REF_NO from [first] where API_REF_NO is not null) order by DELIVERY_DATE, REF_NO";
    }
    if (dlg.DoModal() != IDOK || dlg.m_pick1.IsEmpty()) return FALSE;
    r = SAcsRef();
    r.sRef = dlg.m_pick1;
    if (bDespatch) {
        r.sItem = dlg.m_pick2;
        r.sDespTicket = dlg.m_pick3;
    }
    else r.sUnit = dlg.m_pick2;
    return TRUE;
}

void AcsSetRef(DB* df, const CString& sTyped, const SAcsRef& picked)
{
    SAcsRef r;
    r.sRef = sTyped;
    if (sTyped == picked.sRef) r = picked;
    PutRef(df, r, FALSE);
}

CString AcsRefText(DB* df)
{
    CString sRef = TicketText(df, "API_REF_NO"), sItem = TicketText(df, "API_ITEM_CODE");
    return (AcsIsDespatch(df) && !sItem.IsEmpty()) ? sRef + " / " + sItem : sRef;
}

static const char szNoBinTable[] = "The AllCosmos bin list (ACS_BIN_LOCATION) is not set up yet: run sql/005.";

void AcsAdminBinLocation()
{
    static DB acsbin(IDD_STATUS);   // opened on first use: the table exists only after sql/005
    static BOOL bOpen = FALSE;
    if (!ObjectExists("tables", "ACS_BIN_LOCATION")) {
        AfxMessageBox(szNoBinTable, MB_ICONINFORMATION);
        return;
    }
    if (!bOpen) bOpen = ado(&acsbin, "ACS_BIN_LOCATION");
    if (bOpen) AdminDb(&acsbin);
}

BOOL AcsPickBin(CString& sBin)
{
    if (!ObjectExists("tables", "ACS_BIN_LOCATION")) {
        AfxMessageBox(szNoBinTable, MB_ICONINFORMATION);
        return FALSE;
    }
    CAcsPickDlg dlg;
    dlg.m_title = "AllCosmos Bin Location";
    dlg.m_sql = "select CODE [Bin Location], isnull(DESCRIPTION, '') [Description] from ACS_BIN_LOCATION order by CODE";
    if (dlg.DoModal() != IDOK || dlg.m_pick1.IsEmpty()) return FALSE;
    sBin = dlg.m_pick1;
    return TRUE;
}

// TRUE when sql/008 has added API_LOT_NO to this table.
static BOOL HasLotNo(DB* df)
{
    return AcsIsActive(df) && GetDbFieldNo(df, "API_LOT_NO") > 0;
}

// yyyyMMdd of the 1st weigh: TIMEIN of the saved row, today while the row is not saved yet.
static CString DefaultLotNo(DB* df)
{
    CString s;
    s.Format("select isnull(min(convert(varchar(8), TIMEIN, 112)), '') from [%s] where TICKET = %s",
        df->name, (LPCTSTR)SqlQuote(Ticket(df)));
    CString sDate = Trimmed(SqlText(s));
    return sDate.IsEmpty() ? CTime::GetCurrentTime().Format("%Y%m%d") : sDate;
}

BOOL AcsShowLotBin(CWnd* pDlg, DB* df, int iType)
{
    BOOL bLot = iType == 1 && HasLotNo(df);
    BOOL bBin = iType == 1 && AcsHasBin(df);
    AcsShowCtrls(pDlg, bLot, IDC_ACS_LOTNO_LABEL, IDC_ACS_LOTNO);
    AcsShowCtrls(pDlg, bBin, IDC_ACS_BIN_LABEL, IDC_ACS_BIN, IDC_ACS_BIN_PICK);
    if (bLot) {
        CString sLot = TicketText(df, "API_LOT_NO");
        ((CEdit*)pDlg->GetDlgItem(IDC_ACS_LOTNO))->LimitText(20);
        pDlg->SetDlgItemText(IDC_ACS_LOTNO, sLot.IsEmpty() ? DefaultLotNo(df) : sLot);
    }
    if (bBin) {
        ((CEdit*)pDlg->GetDlgItem(IDC_ACS_BIN))->LimitText(15);
        pDlg->SetDlgItemText(IDC_ACS_BIN, TicketText(df, "API_BIN"));
    }
    return bLot || bBin;
}

static BOOL Required(CWnd* pDlg, UINT id, const char* szName, CString& sText)
{
    pDlg->GetDlgItemText(id, sText);
    sText.TrimLeft();
    sText.TrimRight();
    if (!sText.IsEmpty()) return TRUE;
    pDlg->MessageBox(CString(szName) + " is required for receiving: CSL cannot make the GRN without it.",
                     "AllCosmos", MB_ICONWARNING);
    pDlg->GetDlgItem(id)->SetFocus();
    return FALSE;
}

static BOOL ReadLotBin(CWnd* pDlg, DB* df, CString& sLot, CString& sBin)
{
    if (HasLotNo(df) && !Required(pDlg, IDC_ACS_LOTNO, "Lot No.", sLot)) return FALSE;
    if (AcsHasBin(df) && !Required(pDlg, IDC_ACS_BIN, "Bin Location", sBin)) return FALSE;
    return TRUE;
}

BOOL AcsLotBinOk(CWnd* pDlg, DB* df, int iType)
{
    if (iType != 1) return TRUE;
    CString sLot, sBin;
    if (!ReadLotBin(pDlg, df, sLot, sBin)) return FALSE;
    if (HasLotNo(df)) lset(df, "API_LOT_NO", sLot);
    if (AcsHasBin(df)) lset(df, "API_BIN", sBin);
    return TRUE;
}

static CString FlagText(DB* df, const char* szFlag)
{
    CString s = TicketText(df, szFlag);
    if (s == "Y") return "Sent to AllCosmos OK";
    if (s == "N") return "FAILED, please press Resend";
    return "Not sent yet";
}

static CString StatusLine(const char* szLabel, const CString& sValue)
{
    return "\n" + CString(szLabel) + ": " + (sValue.IsEmpty() ? CString("(blank)") : sValue);
}

static BOOL IsFirstTable(DB* df)
{
    return !_stricmp(df->name, "FIRST");
}

CString AcsStatusText(DB* df, BOOL bLotBinBoxes, CString& sFlags)
{
    sFlags.Empty();
    if (Ticket(df).IsEmpty()) return "";
    CString s;
    if (AcsIsDespatch(df)) {
        s = StatusLine("DO No", TicketText(df, "API_REF_NO"));
        s += StatusLine("Item", TicketText(df, "API_ITEM_CODE"));
        s += StatusLine("Despatch Ticket", TicketText(df, "API_DESP_TICKET"));
    }
    else {
        s = StatusLine("Ref No", TicketText(df, "API_REF_NO"));
        if (!bLotBinBoxes && AcsHasBin(df)) s += StatusLine("Bin Location", TicketText(df, "API_BIN"));
        if (!bLotBinBoxes && HasLotNo(df)) s += StatusLine("Lot No", TicketText(df, "API_LOT_NO"));
    }
    sFlags = StatusLine("1st Weight", FlagText(df, "API_IN_OK"));
    if (!IsFirstTable(df)) sFlags += StatusLine("2nd Weight", FlagText(df, "API_OUT_OK"));
    sFlags = sFlags.Mid(1);   // drop the leading newline
    return s.Mid(1);
}

static DB* TicketTable(const CString& sTable)
{
    if (!sTable.CompareNoCase("WB")) return &wb;
    if (!sTable.CompareNoCase("DESPATCH")) return &despatch;
    return &first;
}

// The Ref No / DO No can still change until the 1st weigh is accepted.
static void OfferNewRefNo(DB* df)
{
    BOOL bDespatch = AcsIsDespatch(df);
    CString sMsg;
    sMsg.Format("Ticket %s, lorry %s: %s is '%s'.\n\nPick a different one from the AllCosmos list?",
        (LPCTSTR)Ticket(df), (LPCTSTR)Trimmed(df->dat[LORRY]), bDespatch ? "DO No" : "Ref No", (LPCTSTR)AcsRefText(df));
    SAcsRef r;
    if (AfxMessageBox(sMsg, MB_YESNO | MB_ICONQUESTION) == IDYES && AcsPickRefNo(bDespatch, r)) {
        PutRef(df, r, TRUE);
    }
}

static void OfferBin(DB* df)
{
    if (AcsIsDespatch(df) || IsFirstTable(df) || !AcsHasBin(df) || !TicketText(df, "API_BIN").IsEmpty()) return;
    CString sBin;
    if (AfxMessageBox("Ticket " + Ticket(df) + ": Bin Location is blank and CSL needs it for the GRN.\n\nPick one now?",
                      MB_YESNO | MB_ICONQUESTION) == IDYES && AcsPickBin(sBin)) {
        SetTicketField(df, "API_BIN", sBin);
    }
}

void AcsResendTicket(DB* df, BOOL bAskIfAccepted)
{
    if (!AcsIsActive(df) || Ticket(df).IsEmpty()) return;
    const char* szFlag = IsFirstTable(df) ? "API_IN_OK" : "API_OUT_OK";
    CString sWasFlag = TicketText(df, szFlag);
    if (bAskIfAccepted && sWasFlag == "Y" && AfxMessageBox("Ticket " + Ticket(df) + " is already accepted by AllCosmos.\n\nSend it again?",
                                         MB_YESNO | MB_ICONQUESTION) != IDYES) return;
    if (TicketText(df, "API_IN_OK") != "Y") OfferNewRefNo(df);
    OfferBin(df);
    if (IsFirstTable(df) ? AcsSendIn(df) : AcsSendOut(df)) {
        AfxMessageBox("Ticket " + Ticket(df) + " accepted by AllCosmos.\n\n" + s_sLastReply, MB_ICONINFORMATION);
    }
    else if (sWasFlag == "Y") {
        SetTicketField(df, szFlag, "Y");   // the website still holds the earlier accepted data
    }
}

void AcsSaveLotBin(CWnd* pDlg, DB* df)
{
    if (Ticket(df).IsEmpty() || AcsIsDespatch(df)) return;
    CString sLot, sBin, sMsg = "Ticket " + Ticket(df) + ": ";
    if (!ReadLotBin(pDlg, df, sLot, sBin)) return;
    if (sLot == TicketText(df, "API_LOT_NO") && sBin == TicketText(df, "API_BIN")) {
        pDlg->MessageBox(sMsg + "Lot No. and Bin Location are unchanged.", "AllCosmos", MB_ICONINFORMATION);
        return;
    }
    SetTicketField(df, "API_LOT_NO", sLot);
    SetTicketField(df, "API_BIN", sBin);
    sMsg += "Lot No. and Bin Location saved.";
    if (IsFirstTable(df)) {
        pDlg->MessageBox(sMsg + "\nThey are sent to AllCosmos with the 2nd weigh.", "AllCosmos", MB_ICONINFORMATION);
    }
    else if (pDlg->MessageBox(sMsg + "\n\nSend the ticket to AllCosmos again now, so the GRN gets them?",
                              "AllCosmos", MB_YESNO | MB_ICONQUESTION) == IDYES) {
        AcsResendTicket(df, FALSE);
    }
}

void AcsResendPending()
{
    if (!AcsIsActive(&first)) {
        AfxMessageBox("AllCosmos API is not set up: run sql/001-003 and fill in API URL, user and password in the profile table.", MB_ICONINFORMATION);
        return;
    }
    const char* szPending =
        " from (select TICKET, 'FIRST' TBL, LORRY, API_REF_NO, API_IN_OK, API_OUT_OK, TIMEIN from [first] where API_IN_OK = 'N'"
        " union all select TICKET, 'WB', LORRY, API_REF_NO, API_IN_OK, API_OUT_OK, TIMEIN from [wb] where API_IN_OK = 'N' or API_OUT_OK = 'N'"
        " union all select TICKET, 'DESPATCH', LORRY, API_REF_NO, API_IN_OK, API_OUT_OK, TIMEIN from [despatch] where API_IN_OK = 'N' or API_OUT_OK = 'N') x";
    if (atoi(SqlText(CString("select count(*)") + szPending)) == 0) {
        AfxMessageBox("No AllCosmos tickets are waiting to be resent.", MB_ICONINFORMATION);
        return;
    }
    CAcsPickDlg dlg;
    dlg.m_title = "AllCosmos - tickets not accepted yet (pick one to resend)";
    dlg.m_sql = CString("select TICKET [Ticket], TBL [Table], isnull(LORRY, '') [Lorry], isnull(API_REF_NO, '') [Ref No / DO No],"
        " isnull(API_IN_OK, '') [1st weigh OK], isnull(API_OUT_OK, '') [2nd weigh OK], convert(varchar(19), TIMEIN, 120) [Time In]")
        + szPending + " order by TIMEIN desc";
    if (dlg.DoModal() != IDOK || dlg.m_pick1.IsEmpty()) return;

    DB* df = TicketTable(dlg.m_pick2);
    if (df->Search(dlg.m_pick1, TICKET, TRUE)) AcsResendTicket(df);
}
