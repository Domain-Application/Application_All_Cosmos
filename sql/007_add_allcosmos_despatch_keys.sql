-- AllcosmosSystem Weighbridge API - Despatch Ticket + Item for DO Time In / DO Time Out.
--   API_DESP_TICKET  on FIRST, WB and DESPATCH: DESPATCH_TICKET.REF_NO of the picked line,
--                    sent as dotimein/dotimeout.despatch_ticket_no.
--   API_ITEM_CODE    DESPATCH_TICKET_SUB.ITEM_CODE of the picked line, sent as item_code.
--   API_REF_NO keeps the DO No. Guide 3.3 / 4.4 / 4.5 (December 2026): one DO can carry several
--   items, each weighed on its own, so a delivery line is Despatch Ticket + DO No + Item.
--   Same columns on all three tables because the 2nd weigh copies FIRST -> DESPATCH by NAME (see 002).
-- Run sql/004 again too (V_ACS_DESPATCH_DO is now one row per Despatch Ticket + DO No + Item).
-- Idempotent: safe to re-run. Refuses to alter a view.

-- USE [allcosmos suasa];   -- TODO: confirm database (PROVIDER.SYS line 1)
SELECT DB_NAME() AS running_on_database;
GO
SELECT name, type_desc FROM sys.objects WHERE name IN ('FIRST', 'WB', 'DESPATCH');
GO

DECLARE @t sysname, @sql nvarchar(1000)
DECLARE c CURSOR LOCAL FAST_FORWARD FOR
    SELECT name FROM (SELECT 'FIRST' AS name UNION ALL SELECT 'WB' UNION ALL SELECT 'DESPATCH') x
OPEN c
FETCH NEXT FROM c INTO @t
WHILE @@FETCH_STATUS = 0
BEGIN
    IF OBJECT_ID('dbo.' + @t, 'U') IS NULL
        PRINT 'SKIPPED ' + @t + ': not a base table in this database (view or missing) - alter its base table instead.'
    ELSE
    BEGIN
        IF COL_LENGTH('dbo.' + @t, 'API_DESP_TICKET') IS NULL
        BEGIN
            SET @sql = N'ALTER TABLE [dbo].[' + @t + N'] ADD [API_DESP_TICKET] [nvarchar](50) NULL'
            EXEC (@sql)
        END
        IF COL_LENGTH('dbo.' + @t, 'API_ITEM_CODE') IS NULL
        BEGIN
            SET @sql = N'ALTER TABLE [dbo].[' + @t + N'] ADD [API_ITEM_CODE] [nvarchar](50) NULL'
            EXEC (@sql)
        END
    END
    FETCH NEXT FROM c INTO @t
END
CLOSE c
DEALLOCATE c
GO

SELECT TABLE_NAME, COLUMN_NAME, DATA_TYPE, CHARACTER_MAXIMUM_LENGTH
FROM INFORMATION_SCHEMA.COLUMNS
WHERE TABLE_NAME IN ('FIRST', 'WB', 'DESPATCH') AND COLUMN_NAME IN ('API_DESP_TICKET', 'API_ITEM_CODE')
ORDER BY TABLE_NAME, COLUMN_NAME;
