import type { Catalogue } from './en'

// Simplified Chinese. We ship one Mandarin translation rather than separate
// simplified/traditional variants, so every `zh-*` system locale lands here.
export const zh: Catalogue = {
  common: {
    save: '保存',
    cancel: '取消',
    delete: '删除',
    edit: '编辑',
    close: '关闭',
    back: '返回',
    next: '下一步',
    finish: '完成',
    skip: '跳过',
    loading: '加载中…',
    saving: '保存中…',
    change: '更改',
    notSet: '未设置',
    optional: '可选'
  },

  nav: {
    home: '主页',
    todo: '待办',
    notes: '笔记',
    calendar: '日历',
    calendarMonth: '月',
    calendarWeek: '周',
    calendarDay: '日',
    calendarSchedule: '日程',
    clock: '闹钟与计时器',
    timeTracker: '时间跟踪',
    alarms: '闹钟',
    timers: '计时器',
    stats: '统计',
    apps: '应用',
    code: '代码',
    achievements: '成就',
    leaderboards: '排行榜',
    devtools: '开发工具',
    games: '游戏',
    settings: '设置',
    hideSidebar: '隐藏侧边栏'
  },

  welcome: {
    title: '欢迎使用 Shiba Track',
    subtitle: '先来设置你的个人资料吧。之后可以随时在设置中更改。',
    stepOf: '第 {current} 步，共 {total} 步',
    languageStep: '选择语言',
    languageHelp: '我们已根据你的系统设置进行选择。',
    usernameStep: '选择用户名',
    usernameHelp: '这是显示在排行榜上的名字。',
    usernamePlaceholder: '你的用户名',
    usernameShuffle: '随机生成',
    usernameTaken: '该用户名已被使用。',
    usernameEmpty: '请输入用户名。',
    avatarStep: '选择头像',
    avatarHelp: '从我们提供的头像中选择，或上传你自己的。',
    avatarUpload: '上传图片',
    countryStep: '你在哪个国家？',
    countryHelp: '用于在你所在国家的排行榜上排名。留空则不参与。',
    countryDetected: '已根据你的位置检测',
    countryNone: '不愿透露',
    customizeStep: '打造你的风格',
    customizeHelp: '选择一个主题和字体。达成成就可以解锁更多主题。',
    customizeTheme: '主题',
    customizeFont: '字体',
    getStarted: '开始使用',
    finishing: '正在设置…'
  },

  auth: {
    signIn: '登录',
    signUp: '注册',
    email: '邮箱',
    password: '密码',
    continueAsGuest: '不创建账户继续',
    signOut: '退出登录',
    uploadPromptTitle: '上传此设备的数据？',
    uploadPromptBody:
      '这台电脑上有本地数据。要将其上传到你的新账户吗？它会成为账户的初始数据。选择"跳过"则从零开始 —— 本地数据仍会保留在此设备上。',
    upload: '上传'
  },

  settings: {
    title: '设置',
    appearance: '外观',
    appearanceDescription: '选择背景主题和字体。带动画的主题需要通过获得成就来解锁。',
    language: '语言',
    languageDescription: '选择应用显示的语言。',
    languageSystem: '跟随系统（{name}）',
    startup: '启动',
    overlay: '悬浮计时器',
    codeTracker: '编程时间统计',
    data: '数据',
    theme: '主题',
    font: '字体',
    textColor: '文字颜色'
  },

  account: {
    title: '账户',
    username: '用户名',
    country: '国家',
    picture: '头像',
    signedInAs: '已登录：{email}',
    guestTitle: '你正在不使用账户的情况下使用 Shiba Track',
    guestBody: '创建账户即可在多个设备间同步数据，并出现在排行榜上。',
    usernameTaken: '该用户名已被使用。',
    usernameEmpty: '用户名不能为空。',
    notSignedIn: '尚未登录。',
    saved: '已保存'
  },

  home: {
    greeting: '欢迎回来',
    todayFocus: '今日专注时长',
    tasksDone: '今日完成的任务',
    recentTimers: '最近的计时器',
    recentNotes: '最近的笔记'
  }
}
