# sql/ - AllcosmosSystem weighbridge API scripts

Run on the app database (PROVIDER.SYS line 1). Every script is idempotent and starts with
`SELECT DB_NAME()` so you can see where it ran. Claude does not run these.

| Script | What | When |
|---|---|---|
| `001_alter_profile_add_allcosmos_api.sql` | `profile.API_URL`, `API_USER`, `API_PASSWORD` | Now |
| `002_alter_ticket_tables_add_allcosmos_fields.sql` | `API_REF_NO`, `API_UNIT`, `API_IN_OK`, `API_OUT_OK` on FIRST, WB, DESPATCH | Now |
| `003_create_allcosmos_api_log_tables.sql` | `AcsApiRequestLog`, `AcsApiResponseLog` | Now |
| `WB_Sync_1_Create_Tables.sql` | The 11 AllcosmosSystem tables the weighbridge reads (`PURCHASE_ORDER` ... `DESPATCH_TICKET_CONFIRMATION`), exactly as the web team defines them (`PKKEY` plain int, no identity). Data arrives later through Sync. **Run on each WB database, not on ALL_COSMOS.** Stops if any of the 11 tables already exists. | Once per WB database, before `004`. |
| `004_create_allcosmos_pick_views.sql` | `V_ACS_RECEIVING_REF`, `V_ACS_DESPATCH_DO` (James's queries) | After `WB_Sync_1_Create_Tables.sql`. Stops with an error if the tables are missing. The lists stay empty until the Sync delivers rows. |
| `005_add_allcosmos_bin_location.sql` | `API_BIN` on FIRST/WB/DESPATCH; `ACS_BIN_LOCATION` (bin pick list) | Any time after `002`. Then enter the site's CSL bin codes on menu 294 Set AllCosmos Bin Location. |
| `006_detail_add_do_qty.sql` | `DO_QTY` (kg) on the detail tables FDATA, WBDATA, DBDATA, above PKKEY (field 24, PKKEY becomes 25). Rebuilds the three tables: **back up first**. Weighbridge-only, not sent to the API. | Any time. Install the new `menu.exe` only after it has run. |
| `007_add_allcosmos_despatch_keys.sql` | `API_DESP_TICKET`, `API_ITEM_CODE` on FIRST, WB, DESPATCH: the Despatch Ticket + Item of the picked DO line (guide 3.3 / 4.4 / 4.5 of 2026-12-04: one DO can carry several items) | With the 2026-12-04 `menu.exe`. **Run `004` again too** (`V_ACS_DESPATCH_DO` is now one row per Despatch Ticket + DO No + Item); both before installing that exe. |
| `008_add_allcosmos_lot_no.sql` | `API_LOT_NO` nvarchar(20) on FIRST, WB, DESPATCH: the receiving Lot No. keyed at the 1st weigh (default = 1st-weigh date `yyyyMMdd`), sent as `ticketout.lot_no`. Column only, no data changed. | With the 2026-12-10 `menu.exe` (before it, or the Lot No. box stays hidden). Safe to run twice. |
| `900_TEST_ONLY_load_website_test_data.sql` | Creates the 11 website tables with the UAT test rows (stand-in for the sync) | **Test databases only.** It creates small stand-in versions of the 11 tables, so it clashes with `WB_Sync_1_Create_Tables.sql` (which stops if they exist). Use one or the other, never both; the real script is the one for production. |

Before 002, check the three tables are real tables, not views (the script prints `type_desc` and
skips a view).

## Turn the integration on

Easiest: **Utility > 35 Company Profile**, group *AllcosmosSystem website link*: type the API URL, API User and
Password and Save. The group shows only after script `001` has run (the three columns must be fields 24 to 26 of
`profile`; the check query at the end of `001` shows their positions). Or fill the values in by SQL
(do not save the password in any file or in git):

```sql
update profile set API_URL = 'https://allcosmos.domainsb.com.my/',   -- UAT
                   API_USER = '<account>', API_PASSWORD = '<password>'
```

`API_URL = NULL` (or blank) turns it off. Restart the app after changing it.

## Check the calls

```sql
select top 50 q.TICKET_NO, q.ENDPOINT, q.REQUEST_TS, s.IS_SUCCESS, s.MESSAGE, q.REQUEST_DATA
from AcsApiRequestLog q left join AcsApiResponseLog s on s.REQUEST_PKKEY = q.PKKEY
order by q.PKKEY desc

select 'FIRST' t, TICKET, API_REF_NO, API_IN_OK, API_OUT_OK from [first] where API_IN_OK = 'N'
union all select 'WB', TICKET, API_REF_NO, API_IN_OK, API_OUT_OK from wb where 'N' in (API_IN_OK, API_OUT_OK)
union all select 'DESPATCH', TICKET, API_REF_NO, API_IN_OK, API_OUT_OK from despatch where 'N' in (API_IN_OK, API_OUT_OK)
```
