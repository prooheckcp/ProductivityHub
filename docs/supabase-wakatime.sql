-- ============================================================================
-- WakaTime history import — schema migration.
-- Run AFTER supabase-schema.sql. Idempotent: safe to re-run.
--
-- Imported hours can't go through the normal client path: pushLeaderboard
-- recomputes all_time_ms from local sessions on every sync (so a server-side
-- addition there would be wiped), and validate_leaderboard_update would reject
-- the jump anyway. So imported time gets its own column that only the service
-- role — i.e. only the wakatime-import edge function — can write.
-- ============================================================================

alter table public.coding_leaderboard
  add column if not exists imported_ms bigint not null default 0;

-- ---- Anti-cheat, updated ----------------------------------------------------
-- Same growth cap as before on all_time_ms, plus: any writer that isn't the
-- service role has its imported_ms silently pinned to the existing value. A
-- tampered client literally cannot move that column.
create or replace function public.validate_leaderboard_update()
returns trigger
language plpgsql
as $$
declare
  factor        constant numeric := 4;
  tolerance_ms  constant bigint  := 7200000; -- 2 hours
  elapsed_ms       bigint;
  allowed_increase bigint;
  actual_increase  bigint;
begin
  -- Belt and braces on identifying the service role: PostgREST sets the DB role
  -- for service-role requests, and the JWT claim is checked two ways because the
  -- flattened `request.jwt.claim.role` setting isn't populated in every path.
  if current_user <> 'service_role'
     and coalesce(
           current_setting('request.jwt.claim.role', true),
           nullif(current_setting('request.jwt.claims', true), '')::jsonb ->> 'role',
           ''
         ) <> 'service_role' then
    new.imported_ms := old.imported_ms;
  end if;

  elapsed_ms := greatest(0, floor(extract(epoch from (now() - old.updated_at)) * 1000))::bigint;
  allowed_increase := (elapsed_ms * factor)::bigint + tolerance_ms;
  actual_increase := new.all_time_ms - old.all_time_ms;

  -- `old.all_time_ms = 0` means no live time has ever been pushed for this
  -- language, which now happens whenever the import created the row first. That
  -- user's first genuine push would otherwise look like an implausible jump and
  -- be rejected, permanently breaking their sync. Letting it through is exactly
  -- as permissive as the INSERT path has always been (no trigger guards inserts),
  -- so this opens nothing that wasn't already open.
  if old.all_time_ms > 0 and actual_increase > allowed_increase then
    raise exception 'Rejected implausible coding-time increase for %: % ms over % ms (max %)',
      new.language, actual_increase, elapsed_ms, allowed_increase
      using errcode = 'check_violation';
  end if;
  new.updated_at := now();
  return new;
end;
$$;

-- ---- One-shot import record -------------------------------------------------
-- Server-side, so a reinstall, a second machine, or wiping local data can't
-- re-import. wakatime_user is kept so importing someone else's account is at
-- least auditable.
create table if not exists public.wakatime_imports (
  user_id uuid primary key references auth.users (id) on delete cascade,
  wakatime_user text,
  cutoff_date date not null,
  total_ms bigint not null,
  skipped_ms bigint not null default 0,
  days int not null default 0,
  top_languages jsonb not null default '[]'::jsonb,
  imported_at timestamptz not null default now()
);

alter table public.wakatime_imports enable row level security;

-- Read your own row (the app asks "have I already imported?"). No insert/update
-- policy at all: only the service role, which bypasses RLS, ever writes here.
drop policy if exists "Users can read their own import record" on public.wakatime_imports;
create policy "Users can read their own import record"
  on public.wakatime_imports for select
  using (auth.uid() = user_id);

-- ---- Read RPCs, updated to include imported history -------------------------
-- Imported hours count for the all-time board only. History from 2023 is not
-- "today" or "this week", so the daily/weekly windows stay live-only.
create or replace function public.get_coding_leaderboard(
  p_language text,
  p_country text default null,
  p_period text default 'all',
  p_limit int default 100
)
returns table (user_id uuid, username text, avatar_url text, country text, ms bigint, rank bigint)
language sql stable as $$
  with base as (
    select cl.user_id, p.username, p.avatar_url, p.country,
      case
        when p_period = 'daily' then cl.today_ms
        when p_period = 'weekly' then cl.week_ms
        else cl.all_time_ms + cl.imported_ms
      end as ms
    from public.coding_leaderboard cl join public.profiles p on p.id = cl.user_id
    where cl.language = p_language
      and (p_country is null or p.country = p_country)
      and (p_period = 'all'
        or (p_period = 'daily' and cl.today_date = (now() at time zone 'utc')::date)
        or (p_period = 'weekly' and cl.week_key = to_char((now() at time zone 'utc'), 'IYYY"-W"IW')))
  ),
  ranked as (select *, rank() over (order by ms desc) as rank from base where ms > 0)
  select user_id, username, avatar_url, country, ms, rank from ranked order by rank limit p_limit;
$$;

create or replace function public.get_my_coding_rank(
  p_language text,
  p_country text default null,
  p_period text default 'all'
)
returns table (rank bigint, ms bigint)
language sql stable as $$
  with base as (
    select cl.user_id,
      case
        when p_period = 'daily' then cl.today_ms
        when p_period = 'weekly' then cl.week_ms
        else cl.all_time_ms + cl.imported_ms
      end as ms
    from public.coding_leaderboard cl join public.profiles p on p.id = cl.user_id
    where cl.language = p_language
      and (p_country is null or p.country = p_country)
      and (p_period = 'all'
        or (p_period = 'daily' and cl.today_date = (now() at time zone 'utc')::date)
        or (p_period = 'weekly' and cl.week_key = to_char((now() at time zone 'utc'), 'IYYY"-W"IW')))
  ),
  ranked as (select user_id, ms, rank() over (order by ms desc) as rank from base where ms > 0)
  select rank, ms from ranked where user_id = auth.uid();
$$;

-- A language someone only has imported history in should still be filterable.
create or replace function public.get_coding_leaderboard_languages()
returns table (language text)
language sql stable as $$
  select distinct language
  from public.coding_leaderboard
  where all_time_ms + imported_ms > 0
  order by language;
$$;

create or replace function public.get_coding_leaderboard_countries()
returns table (country text)
language sql stable as $$
  select distinct p.country
  from public.coding_leaderboard cl join public.profiles p on p.id = cl.user_id
  where p.country is not null and cl.all_time_ms + cl.imported_ms > 0
  order by p.country;
$$;

-- ---- Grants (this project doesn't auto-expose new tables) -------------------
-- Owners read their own import record; that's all the client ever needs.
grant select on public.wakatime_imports to authenticated;

-- The edge function writes as `service_role`. Bypassing RLS is NOT enough —
-- table-level privileges still apply, and this project was created with
-- "Automatically expose new tables" OFF, so nothing is granted implicitly.
-- Without these the function fails with:
--   permission denied for table wakatime_imports
grant select, insert on public.wakatime_imports to service_role;
grant select, insert, update on public.coding_leaderboard to service_role;

notify pgrst, 'reload schema';
