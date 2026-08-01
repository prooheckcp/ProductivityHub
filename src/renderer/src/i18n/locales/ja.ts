import type { Catalogue } from './en'

export const ja: Catalogue = {
  common: {
    save: '保存',
    cancel: 'キャンセル',
    delete: '削除',
    edit: '編集',
    close: '閉じる',
    back: '戻る',
    next: '次へ',
    finish: '完了',
    skip: 'スキップ',
    loading: '読み込み中…',
    saving: '保存中…',
    change: '変更',
    notSet: '未設定',
    optional: '任意'
  },

  nav: {
    home: 'ホーム',
    todo: 'ToDo',
    notes: 'ノート',
    calendar: 'カレンダー',
    calendarMonth: '月',
    calendarWeek: '週',
    calendarDay: '日',
    calendarSchedule: 'スケジュール',
    clock: 'アラームとタイマー',
    timeTracker: '時間計測',
    alarms: 'アラーム',
    timers: 'タイマー',
    stats: '統計',
    apps: 'アプリ',
    code: 'コード',
    achievements: '実績',
    leaderboards: 'ランキング',
    devtools: '開発ツール',
    games: 'ゲーム',
    settings: '設定',
    hideSidebar: 'サイドバーを隠す'
  },

  welcome: {
    title: 'Shiba Track へようこそ',
    subtitle: 'プロフィールを設定しましょう。あとから設定でいつでも変更できます。',
    stepOf: 'ステップ {current}/{total}',
    languageStep: '言語を選択',
    languageHelp: 'システム設定から選択しました。',
    usernameStep: 'ユーザー名を決めましょう',
    usernameHelp: 'ランキングに表示される名前です。',
    usernamePlaceholder: 'ユーザー名',
    usernameShuffle: 'おまかせ',
    usernameTaken: 'そのユーザー名はすでに使われています。',
    usernameEmpty: 'ユーザー名を入力してください。',
    avatarStep: '画像を選択',
    avatarHelp: '用意された画像から選ぶか、自分の画像をアップロードできます。',
    avatarUpload: '画像をアップロード',
    countryStep: 'お住まいの国は？',
    countryHelp: '国別ランキングで順位を付けるために使います。空欄のままにすると参加しません。',
    countryDetected: '現在地から検出しました',
    countryNone: '回答しない',
    customizeStep: '好みに合わせて',
    customizeHelp: 'テーマとフォントを選びましょう。実績を達成すると新しいテーマが解放されます。',
    customizeTheme: 'テーマ',
    customizeFont: 'フォント',
    getStarted: 'はじめる',
    finishing: '準備しています…'
  },

  auth: {
    signIn: 'ログイン',
    signUp: '新規登録',
    email: 'メールアドレス',
    password: 'パスワード',
    continueAsGuest: 'アカウントなしで続ける',
    signOut: 'ログアウト',
    uploadPromptTitle: 'この端末のデータをアップロードしますか？',
    uploadPromptBody:
      'このコンピューターにローカルデータがあります。新しいアカウントにアップロードしますか？これがアカウントの初期データになります。「スキップ」を選ぶと最初から始めます。ローカルデータはこの端末に残ります。',
    upload: 'アップロード'
  },

  settings: {
    title: '設定',
    appearance: '外観',
    appearanceDescription:
      '背景テーマとフォントを選べます。アニメーション付きのテーマは実績を達成すると解放されます。',
    language: '言語',
    languageDescription: 'アプリの表示言語を選択します。',
    languageSystem: 'システムに合わせる（{name}）',
    startup: '起動',
    overlay: 'フローティングタイマー',
    codeTracker: 'コーディング計測',
    data: 'データ',
    theme: 'テーマ',
    font: 'フォント',
    textColor: '文字色'
  },

  account: {
    title: 'アカウント',
    username: 'ユーザー名',
    country: '国',
    picture: 'プロフィール画像',
    signedInAs: '{email} でログイン中',
    guestTitle: 'アカウントなしで Shiba Track を使用中',
    guestBody:
      'アカウントを作成すると、複数の端末でデータを同期でき、ランキングにも参加できます。',
    usernameTaken: 'そのユーザー名はすでに使われています。',
    usernameEmpty: 'ユーザー名を入力してください。',
    notSignedIn: 'ログインしていません。',
    saved: '保存しました'
  },

  home: {
    greeting: 'おかえりなさい',
    todayFocus: '今日の集中時間',
    tasksDone: '今日完了したタスク',
    recentTimers: '最近のタイマー',
    recentNotes: '最近のノート'
  }
}
