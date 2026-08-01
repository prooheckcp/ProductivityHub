import type { Catalogue } from './en'

// Brazilian Portuguese — chosen over European for reach (roughly 200M speakers
// against 10M). Swapping to pt-PT is a matter of editing this file plus the flag
// in shared/languages.ts; nothing else keys off the variant.
export const pt: Catalogue = {
  common: {
    save: 'Salvar',
    cancel: 'Cancelar',
    delete: 'Excluir',
    edit: 'Editar',
    close: 'Fechar',
    back: 'Voltar',
    next: 'Avançar',
    finish: 'Concluir',
    skip: 'Pular',
    loading: 'Carregando…',
    saving: 'Salvando…',
    change: 'Alterar',
    notSet: 'Não definido',
    optional: 'opcional'
  },

  nav: {
    home: 'Início',
    todo: 'Tarefas',
    notes: 'Notas',
    calendar: 'Calendário',
    calendarMonth: 'Mês',
    calendarWeek: 'Semana',
    calendarDay: 'Dia',
    calendarSchedule: 'Agenda',
    clock: 'Alarmes e timers',
    timeTracker: 'Rastreador de tempo',
    alarms: 'Alarmes',
    timers: 'Timers',
    stats: 'Estatísticas',
    apps: 'Apps',
    code: 'Código',
    achievements: 'Conquistas',
    leaderboards: 'Rankings',
    devtools: 'Ferramentas de dev',
    games: 'Jogos',
    settings: 'Configurações',
    hideSidebar: 'Ocultar barra lateral'
  },

  welcome: {
    title: 'Bem-vindo ao Shiba Track',
    subtitle: 'Vamos configurar seu perfil. Você pode mudar tudo isso depois nas configurações.',
    stepOf: 'Etapa {current} de {total}',
    languageStep: 'Escolha seu idioma',
    languageHelp: 'Selecionamos com base nas configurações do seu sistema.',
    usernameStep: 'Escolha um nome de usuário',
    usernameHelp: 'É o nome exibido nos rankings.',
    usernamePlaceholder: 'Seu nome de usuário',
    usernameShuffle: 'Surpreenda-me',
    usernameTaken: 'Esse nome de usuário já está em uso.',
    usernameEmpty: 'Digite um nome de usuário.',
    avatarStep: 'Escolha uma imagem',
    avatarHelp: 'Escolha uma das nossas ou envie a sua.',
    avatarUpload: 'Enviar uma imagem',
    countryStep: 'Onde você está?',
    countryHelp:
      'Usado para classificar você no ranking do seu país. Deixe em branco para ficar de fora.',
    countryDetected: 'Detectado pela sua localização',
    countryNone: 'Prefiro não dizer',
    customizeStep: 'Deixe do seu jeito',
    customizeHelp:
      'Escolha um tema e uma fonte. Mais temas são desbloqueados conforme você ganha conquistas.',
    customizeTheme: 'Tema',
    customizeFont: 'Fonte',
    getStarted: 'Começar',
    finishing: 'Preparando tudo…'
  },

  auth: {
    signIn: 'Entrar',
    signUp: 'Criar conta',
    email: 'E-mail',
    password: 'Senha',
    continueAsGuest: 'Continuar sem conta',
    signOut: 'Sair',
    uploadPromptTitle: 'Enviar os dados deste dispositivo?',
    uploadPromptBody:
      'Você tem dados locais neste computador. Deseja enviá-los para sua nova conta? Eles se tornarão os dados iniciais da conta. Escolha Pular para começar do zero — seus dados locais continuam neste dispositivo.',
    upload: 'Enviar'
  },

  settings: {
    title: 'Configurações',
    appearance: 'Aparência',
    appearanceDescription:
      'Escolha um tema de fundo e uma fonte. Temas com animações são desbloqueados ao ganhar conquistas.',
    language: 'Idioma',
    languageDescription: 'Escolha o idioma em que o app é exibido.',
    languageSystem: 'Usar o do sistema ({name})',
    startup: 'Inicialização',
    overlay: 'Timer flutuante',
    codeTracker: 'Rastreador de código',
    data: 'Dados',
    theme: 'Tema',
    font: 'Fonte',
    textColor: 'Cor do texto'
  },

  account: {
    title: 'Conta',
    username: 'Nome de usuário',
    country: 'País',
    picture: 'Foto de perfil',
    signedInAs: 'Conectado como {email}',
    guestTitle: 'Você está usando o Shiba Track sem uma conta',
    guestBody:
      'Crie uma conta para sincronizar seus dados entre dispositivos e aparecer nos rankings.',
    usernameTaken: 'Esse nome de usuário já está em uso.',
    usernameEmpty: 'O nome de usuário não pode ficar vazio.',
    notSignedIn: 'Não conectado.',
    saved: 'Salvo'
  },

  home: {
    greeting: 'Bem-vindo de volta',
    todayFocus: 'Foco de hoje',
    tasksDone: 'Tarefas concluídas hoje',
    recentTimers: 'Timers recentes',
    recentNotes: 'Notas recentes'
  }
}
