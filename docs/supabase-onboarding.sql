-- ============================================================================
-- Welcome screen / first-run onboarding.
-- Run AFTER supabase-schema.sql. Idempotent: safe to re-run.
--
-- `onboarded_at` records that the user has been through the welcome flow. It
-- lives on the profile rather than in localStorage so it follows the account:
-- signing in on a second machine must NOT re-prompt someone who has already
-- chosen their username, picture and country.
-- ============================================================================

alter table public.profiles add column if not exists onboarded_at timestamptz;

-- Backfill every profile that already exists. Without this, the welcome screen
-- would appear for the entire existing user base on next launch and ask them to
-- re-pick things they've already set.
update public.profiles
   set onboarded_at = coalesce(onboarded_at, created_at, now())
 where onboarded_at is null;

-- Existing RLS policies on `profiles` already cover this column: owners may
-- insert/update their own row, and the table is publicly readable. Nothing new
-- to grant — `onboarded_at` is written by the same authenticated upsert that
-- writes username/avatar/country when the welcome screen is completed.

notify pgrst, 'reload schema';
