import { createContext, useCallback, useContext, useEffect, useMemo, useRef, useState } from 'react'
import type { JSX, ReactNode } from 'react'
import { isAuthRetryableFetchError, type User } from '@supabase/supabase-js'
import type { DataBundle } from '@shared/types'
import { isSupabaseConfigured, supabase } from '../supabase/client'
import { bundleHasData, pullRemote, pushRemote, startPushEngine, type RemoteData } from '../sync/syncEngine'

// Gate states that decide what the app shell renders:
//  - loading:  still resolving the persisted session/identity
//  - needs-auth: show the login screen
//  - guest / authenticated: render the app
export type AuthStatus = 'loading' | 'needs-auth' | 'guest' | 'authenticated'

export type OAuthProvider = 'google' | 'github'

export type SignResult = { error: string | null; needsConfirmation?: boolean }

type AuthContextValue = {
  status: AuthStatus
  user: User | null
  supabaseEnabled: boolean
  authError: string | null
  uploadPromptOpen: boolean
  resolveUploadPrompt: (upload: boolean) => void
  signInWithPassword: (email: string, password: string) => Promise<SignResult>
  signUp: (email: string, password: string) => Promise<SignResult>
  signInWithOAuth: (provider: OAuthProvider) => Promise<SignResult>
  continueAsGuest: () => Promise<void>
  /** True while the login screen was opened from inside the app. */
  signInOpen: boolean
  openSignIn: () => void
  closeSignIn: () => Promise<void>
  signOut: () => Promise<void>
}

const AuthContext = createContext<AuthContextValue | null>(null)

// How often to retry restoring the session while Supabase is unreachable.
const SESSION_RETRY_MS = 60 * 1000

// Full reload is only used for logout (back to the login screen). The login
// path mounts the app in-place instead — the app tree isn't mounted while the
// login screen shows, so flipping status to 'authenticated' mounts it fresh
// against the account's data dir. Long-lived providers that DON'T remount
// (ThemeProvider) listen for this event to re-read after the dir switch.
function notifyDataReloaded(): void {
  window.dispatchEvent(new Event('app:data-reloaded'))
}

export function AuthProvider({ children }: { children: ReactNode }): JSX.Element {
  const [status, setStatus] = useState<AuthStatus>('loading')
  const [user, setUser] = useState<User | null>(null)
  const [authError, setAuthError] = useState<string | null>(null)
  const [uploadResolver, setUploadResolver] = useState<((upload: boolean) => void) | null>(null)
  // True while the user opened the login screen from inside the app (guest, or
  // an account whose session is still unresolved). The ref lets the background
  // session retry see it without re-running its effect: a pending retry must
  // not yank the user back out of the login screen they asked for.
  const [signInOpen, setSignInOpen] = useState(false)
  const signInOpenRef = useRef(false)
  const setSignInOpenBoth = useCallback((open: boolean): void => {
    signInOpenRef.current = open
    setSignInOpen(open)
  }, [])

  // Opens the "upload local data?" modal and resolves once the user answers.
  const askUpload = useCallback((): Promise<boolean> => {
    return new Promise<boolean>((resolve) => {
      setUploadResolver(() => (upload: boolean) => {
        setUploadResolver(null)
        resolve(upload)
      })
    })
  }, [])

  // Switch to the account's data dir, reconcile local vs cloud, then mount the
  // app. Captures the guest bundle BEFORE switching identity (current dir is
  // guest). Existing cloud data is adopted; a brand-new account may offer to
  // seed itself from local (guest) data — but only once per machine, ever.
  const completeLogin = useCallback(
    async (u: User): Promise<void> => {
      const identityBefore = await window.api.auth.getState()
      // The guest pool is shared by every account on this machine, so it may be
      // adopted exactly once. Previously nothing recorded the adoption, and each
      // new account inherited the same timers, sessions and achievements from it
      // — which then got pushed to the leaderboards under the new user's id.
      // Only a guest dir can be adopted: when an account's session expired, its
      // dir stays active behind the login screen, and that data belongs to it,
      // not to whichever account signs in next.
      const guestDataAvailable = identityBefore.mode === 'guest' && identityBefore.guestDataClaimedBy === null
      const guestBundle = guestDataAvailable
        ? await window.api.data.getBundle() // current dir = guest
        : null

      await window.api.auth.setIdentity('account', u.id, true)
      const accountBundle = await window.api.data.getBundle() // account dir now active

      // Adopt the guest pool into this account and mark it claimed, so no later
      // account is ever offered it again.
      const adoptGuestData = async (bundle: DataBundle): Promise<void> => {
        await window.api.data.restoreBundle(bundle)
        await window.api.auth.claimGuestData(u.id)
      }

      // LOCAL-FIRST: if this machine already has data for the account, it is
      // authoritative — NEVER overwrite it with the cloud (which could be
      // staler and cause data loss). The push engine started below backs it up
      // on its own schedule, so nothing is uploaded here.
      if (!bundleHasData(accountBundle)) {
        // The account dir is empty on this machine. Safe to seed it.
        let remote: RemoteData = null
        let pullFailed = false
        try {
          remote = await pullRemote(u.id)
        } catch {
          pullFailed = true
        }

        if (!pullFailed && remote && bundleHasData(remote.bundle)) {
          // Existing account, restore its cloud data onto this fresh machine.
          await window.api.data.restoreBundle(remote.bundle)
        } else if (guestBundle && bundleHasData(guestBundle)) {
          // Empty account + an unclaimed guest pool. ALWAYS ask, including when
          // the cloud was unreachable: silently seeding here is what put one
          // machine's guest timers into brand-new accounts. Declining leaves the
          // account empty, which is the correct state for a new account.
          const wantsUpload = await askUpload()
          if (wantsUpload) await adoptGuestData(guestBundle)
          try {
            await pushRemote(u.id, wantsUpload ? await window.api.data.getBundle() : accountBundle)
          } catch {
            // offline — the push engine will retry
          }
        } else {
          try {
            await pushRemote(u.id, accountBundle)
          } catch {
            // offline — the push engine will retry
          }
        }
      }

      notifyDataReloaded()
      setUser(u)
      setAuthError(null)
      setSignInOpenBoth(false)
      setStatus('authenticated')
    },
    [askUpload, setSignInOpenBoth]
  )

  useEffect(() => {
    let cancelled = false
    let retryHandle: ReturnType<typeof setTimeout> | null = null

    async function resolve(): Promise<void> {
      const mainState = await window.api.auth.getState()
      if (cancelled) return

      // An account is already active on this machine: its data is local and
      // authoritative, so render it now. getSession() may have to refresh an
      // expired token over the network first, which takes ~40s to fail while
      // Supabase is unreachable — that must not hold the window on a blank
      // splash. The session resolves below in the background; uploads start
      // only once it does (the push engine needs `user`).
      if (mainState.mode === 'account' && mainState.userId && !signInOpenRef.current) setStatus('authenticated')

      const {
        data: { session },
        error
      } = await supabase.auth.getSession()
      if (cancelled) return

      // The token refresh failed for a transient reason (offline, or Supabase
      // returning 5xx/522). supabase-js keeps the session stored in that case,
      // but still reports `session: null`. That is NOT a sign-out: stay on the
      // account's data dir and keep retrying, rather than silently switching
      // to the guest dir (which made tracked data look lost).
      if (!session && isAuthRetryableFetchError(error) && mainState.mode === 'account') {
        if (!signInOpenRef.current) setStatus('authenticated')
        retryHandle = setTimeout(resolve, SESSION_RETRY_MS)
        return
      }

      if (session) {
        if (mainState.mode !== 'account' || mainState.userId !== session.user.id) {
          // Session exists but the identity dir isn't set up yet — run full login.
          await completeLogin(session.user)
          return
        }
        // Identity matches. Local data on this machine is authoritative — do NOT
        // pull/restore on startup (that risked overwriting newer local data with
        // a staler cloud copy). The push engine backs local up to the cloud.
        // A restored session also completes a login screen the user opened.
        setUser(session.user)
        setSignInOpenBoth(false)
        if (!cancelled) setStatus('authenticated')
        return
      }

      // No session.
      if (mainState.mode === 'account') {
        // The session is gone for good (expired or revoked server-side). Ask the
        // user to sign in again, but keep this account's data dir active: the
        // tracker keeps recording into it, and signing back in resumes it.
        // Switching to the guest dir here silently split tracked data between
        // two places. Only an explicit sign-out moves to the guest dir.
        setStatus('needs-auth')
        return
      }
      if (mainState.skipLogin && mainState.mode === 'guest') setStatus('guest')
      else setStatus('needs-auth')
    }

    resolve()
    return () => {
      cancelled = true
      if (retryHandle) clearTimeout(retryHandle)
    }
  }, [completeLogin, setSignInOpenBoth])

  // Push local changes to the cloud while signed in.
  useEffect(() => {
    if (status !== 'authenticated' || !user) return
    return startPushEngine(user.id)
  }, [status, user])

  // Complete a social sign-in: the browser redirects to shibatrack://auth-callback
  // ?code=..., the main process forwards it here, and we exchange it for a session.
  useEffect(() => {
    return window.api.auth.onDeepLink(async (url) => {
      try {
        const code = new URL(url).searchParams.get('code')
        if (!code) return
        const { data, error } = await supabase.auth.exchangeCodeForSession(code)
        if (error || !data.session) {
          setAuthError(error?.message ?? 'Sign-in could not be completed. Please try again.')
          return
        }
        await completeLogin(data.session.user)
      } catch (err) {
        setAuthError(err instanceof Error ? err.message : 'Sign-in failed.')
      }
    })
  }, [completeLogin])

  const value = useMemo<AuthContextValue>(
    () => ({
      status,
      user,
      supabaseEnabled: isSupabaseConfigured,
      authError,
      uploadPromptOpen: uploadResolver !== null,
      resolveUploadPrompt: (upload) => uploadResolver?.(upload),
      signInWithPassword: async (email, password) => {
        setAuthError(null)
        const { data, error } = await supabase.auth.signInWithPassword({ email, password })
        if (error) return { error: error.message }
        await completeLogin(data.user)
        return { error: null }
      },
      signUp: async (email, password) => {
        setAuthError(null)
        const { data, error } = await supabase.auth.signUp({ email, password })
        if (error) return { error: error.message }
        // Supabase obfuscates "email already registered" (to prevent enumeration)
        // by returning a user with an empty `identities` array and no session.
        if (data.user && Array.isArray(data.user.identities) && data.user.identities.length === 0) {
          return { error: 'An account with this email already exists — try signing in instead.' }
        }
        if (!data.session) return { error: null, needsConfirmation: true }
        await completeLogin(data.session.user)
        return { error: null }
      },
      signInWithOAuth: async (provider) => {
        setAuthError(null)
        const { data, error } = await supabase.auth.signInWithOAuth({
          provider,
          options: { skipBrowserRedirect: true, redirectTo: 'shibatrack://auth-callback' }
        })
        if (error) return { error: error.message }
        if (data?.url) await window.api.system.openExternal(data.url)
        // Completion happens asynchronously via the deep-link handler above.
        return { error: null }
      },
      continueAsGuest: async () => {
        setSignInOpenBoth(false)
        await window.api.auth.setIdentity('guest', null, true)
        setStatus('guest')
      },
      signInOpen,
      // Show the login screen without signing out or switching data dirs.
      // Signing out first (what "Sign in" used to do) needs the network, so it
      // hung for ~20s while Supabase was unreachable and then moved an account
      // whose session was merely pending over to the guest dir.
      openSignIn: () => {
        setAuthError(null)
        setSignInOpenBoth(true)
        setStatus('needs-auth')
      },
      // Leave a login screen opened from the app: back to whatever was active.
      closeSignIn: async () => {
        setSignInOpenBoth(false)
        const mainState = await window.api.auth.getState()
        setStatus(mainState.mode === 'account' ? 'authenticated' : 'guest')
      },
      signOut: async () => {
        await supabase.auth.signOut()
        await window.api.auth.setIdentity('guest', null, false)
        window.location.reload()
      }
    }),
    [status, user, authError, uploadResolver, completeLogin, signInOpen, setSignInOpenBoth]
  )

  return <AuthContext.Provider value={value}>{children}</AuthContext.Provider>
}

export function useAuth(): AuthContextValue {
  const context = useContext(AuthContext)
  if (!context) throw new Error('useAuth must be used within an AuthProvider')
  return context
}
