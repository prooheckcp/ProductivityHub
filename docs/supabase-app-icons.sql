-- Shiba Track — crowdsourced app icons for the Dev Tools / Games leaderboards.
-- Run this once in the Supabase dashboard → SQL Editor → New query → Run.
-- It is safe to re-run (idempotent).
--
-- Why this exists: leaderboard items are real desktop apps, and a client can only
-- extract an icon for apps installed on THAT machine. So every user who does have
-- one contributes it once, and everyone else gets an icon for apps they've never
-- installed. No artwork ships in the app binary.

-- ============================================================================
-- app_icons: one icon per (category, item). Public read, writes only through
-- contribute_app_icon() below.
-- ============================================================================
create table if not exists public.app_icons (
  category text not null,
  item text not null,
  data_url text not null,
  -- Provenance only ('darwin' | 'win32' | 'linux'). Icons aren't keyed by
  -- platform: one icon per item is the point, whoever gets there first.
  platform text,
  contributed_by uuid references auth.users (id) on delete set null,
  -- Moderation: hide a bad icon by setting this instead of deleting the row.
  -- Deleting would just let the next client re-contribute the same bad icon;
  -- a blocked row still occupies the key, so contributions are refused forever.
  blocked boolean not null default false,
  created_at timestamptz not null default now(),
  primary key (category, item),
  constraint app_icons_category_valid check (category in ('devtools', 'games')),
  -- Only small PNG data URLs. The client rasterises app icons at 64px, which
  -- lands around 4-20KB; the ceiling stops a rogue client parking arbitrary
  -- payloads in a publicly-readable table.
  constraint app_icons_png check (data_url like 'data:image/png;base64,%'),
  constraint app_icons_size check (length(data_url) between 100 and 65536)
);

alter table public.app_icons enable row level security;

-- Public read, minus anything moderated away.
drop policy if exists "App icons are readable by everyone" on public.app_icons;
create policy "App icons are readable by everyone"
  on public.app_icons for select
  using (not blocked);

-- NOTE: there are deliberately NO insert/update/delete policies. With RLS on and
-- no write policy, a client cannot INSERT, overwrite, or delete an icon directly
-- — every write goes through contribute_app_icon(), which validates first. That's
-- what keeps a landed icon from being vandalised later.

-- ============================================================================
-- contribute_app_icon: offer an icon for an app you actually track.
-- Returns true if the icon was accepted (or already present), false if the
-- contribution was rejected. Never raises, so a client can fire-and-forget.
-- ============================================================================
create or replace function public.contribute_app_icon(
  p_category text,
  p_item text,
  p_data_url text,
  p_platform text default null
)
returns boolean
language plpgsql
security definer
set search_path = public
as $$
declare
  v_user uuid := auth.uid();
begin
  if v_user is null then
    return false;
  end if;

  -- Shape checks mirror the table constraints so a malformed contribution comes
  -- back as a clean false instead of a constraint violation.
  if p_category not in ('devtools', 'games')
     or p_item is null or length(p_item) = 0 or length(p_item) > 100
     or p_data_url is null
     or p_data_url not like 'data:image/png;base64,%'
     or length(p_data_url) < 100
     or length(p_data_url) > 65536 then
    return false;
  end if;

  -- You may only contribute an icon for an app you actually track: there has to
  -- be a ranked row of your own for this exact (category, item). This reuses the
  -- anti-cheat-guarded app_leaderboard as evidence the app is real and installed,
  -- and it constrains the table to catalog items without duplicating the TS
  -- catalog into SQL.
  if not exists (
    select 1
    from public.app_leaderboard al
    where al.user_id = v_user
      and al.category = p_category
      and al.item = p_item
      and al.all_time_ms > 0
  ) then
    return false;
  end if;

  -- First contribution wins. A later one — including for a blocked row — is
  -- silently ignored.
  insert into public.app_icons (category, item, data_url, platform, contributed_by)
  values (p_category, p_item, p_data_url, p_platform, v_user)
  on conflict (category, item) do nothing;

  return true;
end;
$$;

-- ============================================================================
-- CRITICAL: expose to the Data API roles (this project has "Automatically expose
-- new tables" OFF — without these grants PostgREST reports "Could not find the
-- table public.app_icons in the schema cache"). RLS above still governs rows.
-- Only SELECT is granted: writes have no policy and must go through the RPC.
-- ============================================================================
grant usage on schema public to anon, authenticated;
grant select on public.app_icons to anon, authenticated;
grant execute on function public.contribute_app_icon(text, text, text, text) to authenticated;

notify pgrst, 'reload schema';
