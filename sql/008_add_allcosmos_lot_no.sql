-- AllcosmosSystem Weighbridge API - Lot No for the receiving Ticket Out (CSL GRN).
--   API_LOT_NO  on FIRST, WB and DESPATCH: the Lot No keyed at the receiving 1st weigh (filled with the
--               1st-weigh date yyyyMMdd, can be changed), sent as ticketout.lot_no (website max 20).
--               Separate from LOTNO, which stays the Supplier Lot No typed by the operator.
--               Same column on all three tables because the 2nd weigh copies FIRST -> WB/DESPATCH by NAME.
-- Idempotent: safe to re-run. Refuses to alter a view. Adds a column only; no data is changed.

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
    ELSE IF COL_LENGTH('dbo.' + @t, 'API_LOT_NO') IS NULL
    BEGIN
        SET @sql = N'ALTER TABLE [dbo].[' + @t + N'] ADD [API_LOT_NO] [nvarchar](20) NULL'
        EXEC (@sql)
    END
    FETCH NEXT FROM c INTO @t
END
CLOSE c
DEALLOCATE c
GO

SELECT TABLE_NAME, COLUMN_NAME, DATA_TYPE, CHARACTER_MAXIMUM_LENGTH
FROM INFORMATION_SCHEMA.COLUMNS
WHERE TABLE_NAME IN ('FIRST', 'WB', 'DESPATCH') AND COLUMN_NAME = 'API_LOT_NO'
ORDER BY TABLE_NAME;
