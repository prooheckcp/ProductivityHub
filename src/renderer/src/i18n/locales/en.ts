// English is the source catalogue: every other locale is typed against it, so
// adding a key here turns into a compile error in the four translations until
// they're filled in. That's deliberate — a missing translation should be caught
// at build time, not discovered by a user staring at an English string.
//
// Keys are grouped by surface. Placeholders use {name} and are substituted by
// `t()` (see ../I18nContext.tsx).

export const en = {
  common: {
    save: 'Save',
    cancel: 'Cancel',
    delete: 'Delete',
    edit: 'Edit',
    close: 'Close',
    back: 'Back',
    next: 'Next',
    finish: 'Finish',
    skip: 'Skip',
    loading: 'Loading…',
    saving: 'Saving…',
    change: 'Change',
    notSet: 'Not set',
    optional: 'optional'
  },

  nav: {
    home: 'Home',
    todo: 'To-Do',
    notes: 'Notes',
    calendar: 'Calendar',
    calendarMonth: 'Month',
    calendarWeek: 'Week',
    calendarDay: 'Day',
    calendarSchedule: 'Schedule',
    clock: 'Alarms & Timers',
    timeTracker: 'Time Tracker',
    alarms: 'Alarms',
    timers: 'Timers',
    stats: 'Stats',
    apps: 'Apps',
    code: 'Code',
    achievements: 'Achievements',
    leaderboards: 'Leaderboards',
    devtools: 'Developer Tools',
    games: 'Games',
    settings: 'Settings',
    hideSidebar: 'Hide sidebar'
  },

  welcome: {
    title: 'Welcome to Shiba Track',
    subtitle: "Let's set up your profile. You can change any of this later in Settings.",
    stepOf: 'Step {current} of {total}',
    languageStep: 'Choose your language',
    languageHelp: 'We picked this from your system settings.',
    usernameStep: 'Pick a username',
    usernameHelp: 'This is the name shown on the leaderboards.',
    usernamePlaceholder: 'Your username',
    usernameShuffle: 'Surprise me',
    usernameTaken: 'That username is already taken.',
    usernameEmpty: 'Please enter a username.',
    avatarStep: 'Choose a picture',
    avatarHelp: 'Pick one of ours, or upload your own.',
    avatarUpload: 'Upload a picture',
    countryStep: 'Where are you?',
    countryHelp: 'Used to rank you on your country’s leaderboard. Leave it blank to stay out of it.',
    countryDetected: 'Detected from your location',
    countryNone: 'Prefer not to say',
    customizeStep: 'Make it yours',
    customizeHelp: 'Pick a theme and a font. More themes unlock as you earn achievements.',
    customizeTheme: 'Theme',
    customizeFont: 'Font',
    getStarted: 'Get started',
    finishing: 'Setting things up…'
  },

  auth: {
    signIn: 'Sign in',
    signUp: 'Sign up',
    email: 'Email',
    password: 'Password',
    continueAsGuest: 'Continue without an account',
    signOut: 'Sign out',
    uploadPromptTitle: "Upload this device's data?",
    uploadPromptBody:
      'You have local data on this computer. Upload it to your new account? This becomes your account’s starting data. Choose Skip to start fresh — your local data stays on this device.',
    upload: 'Upload'
  },

  settings: {
    title: 'Settings',
    appearance: 'Appearance',
    appearanceDescription:
      'Pick a background theme and a font. Themes with animations are unlocked by earning achievements.',
    language: 'Language',
    languageDescription: 'Choose the language the app is shown in.',
    languageSystem: 'Match my system ({name})',
    startup: 'Startup',
    overlay: 'Floating timer overlay',
    codeTracker: 'Coding tracker',
    data: 'Data',
    theme: 'Theme',
    font: 'Font',
    textColor: 'Text colour'
  },

  account: {
    title: 'Account',
    username: 'Username',
    country: 'Country',
    picture: 'Profile picture',
    signedInAs: 'Signed in as {email}',
    guestTitle: 'You’re using Shiba Track without an account',
    guestBody: 'Create an account to sync your data across devices and appear on the leaderboards.',
    usernameTaken: 'That username is already taken.',
    usernameEmpty: 'Username cannot be empty.',
    notSignedIn: 'Not signed in.',
    saved: 'Saved'
  },

  home: {
    greeting: 'Welcome back',
    todayFocus: 'Focused today',
    tasksDone: 'Tasks completed today',
    recentTimers: 'Recent timers',
    recentNotes: 'Recent notes'
  }
}

export type Catalogue = typeof en
