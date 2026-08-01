import type { Catalogue } from './en'

export const es: Catalogue = {
  common: {
    save: 'Guardar',
    cancel: 'Cancelar',
    delete: 'Eliminar',
    edit: 'Editar',
    close: 'Cerrar',
    back: 'Atrás',
    next: 'Siguiente',
    finish: 'Finalizar',
    skip: 'Omitir',
    loading: 'Cargando…',
    saving: 'Guardando…',
    change: 'Cambiar',
    notSet: 'Sin definir',
    optional: 'opcional'
  },

  nav: {
    home: 'Inicio',
    todo: 'Tareas',
    notes: 'Notas',
    calendar: 'Calendario',
    calendarMonth: 'Mes',
    calendarWeek: 'Semana',
    calendarDay: 'Día',
    calendarSchedule: 'Agenda',
    clock: 'Alarmas y temporizadores',
    timeTracker: 'Registro de tiempo',
    alarms: 'Alarmas',
    timers: 'Temporizadores',
    stats: 'Estadísticas',
    apps: 'Apps',
    code: 'Código',
    achievements: 'Logros',
    leaderboards: 'Clasificaciones',
    devtools: 'Herramientas de desarrollo',
    games: 'Juegos',
    settings: 'Ajustes',
    hideSidebar: 'Ocultar barra lateral'
  },

  welcome: {
    title: 'Te damos la bienvenida a Shiba Track',
    subtitle: 'Vamos a configurar tu perfil. Puedes cambiar todo esto más adelante en los ajustes.',
    stepOf: 'Paso {current} de {total}',
    languageStep: 'Elige tu idioma',
    languageHelp: 'Lo hemos elegido según la configuración de tu sistema.',
    usernameStep: 'Elige un nombre de usuario',
    usernameHelp: 'Es el nombre que aparece en las clasificaciones.',
    usernamePlaceholder: 'Tu nombre de usuario',
    usernameShuffle: 'Sorpréndeme',
    usernameTaken: 'Ese nombre de usuario ya está en uso.',
    usernameEmpty: 'Introduce un nombre de usuario.',
    avatarStep: 'Elige una imagen',
    avatarHelp: 'Elige una de las nuestras o sube la tuya.',
    avatarUpload: 'Subir una imagen',
    countryStep: '¿Dónde estás?',
    countryHelp:
      'Se usa para clasificarte en la tabla de tu país. Déjalo en blanco para no aparecer.',
    countryDetected: 'Detectado por tu ubicación',
    countryNone: 'Prefiero no decirlo',
    customizeStep: 'Dale tu estilo',
    customizeHelp:
      'Elige un tema y una fuente. Consigue logros para desbloquear más temas.',
    customizeTheme: 'Tema',
    customizeFont: 'Fuente',
    getStarted: 'Empezar',
    finishing: 'Preparando todo…'
  },

  auth: {
    signIn: 'Iniciar sesión',
    signUp: 'Crear cuenta',
    email: 'Correo electrónico',
    password: 'Contraseña',
    continueAsGuest: 'Continuar sin cuenta',
    signOut: 'Cerrar sesión',
    uploadPromptTitle: '¿Subir los datos de este dispositivo?',
    uploadPromptBody:
      'Tienes datos locales en este ordenador. ¿Quieres subirlos a tu nueva cuenta? Se convertirán en los datos iniciales de la cuenta. Elige Omitir para empezar de cero: tus datos locales seguirán en este dispositivo.',
    upload: 'Subir'
  },

  settings: {
    title: 'Ajustes',
    appearance: 'Apariencia',
    appearanceDescription:
      'Elige un tema de fondo y una fuente. Los temas con animaciones se desbloquean al conseguir logros.',
    language: 'Idioma',
    languageDescription: 'Elige el idioma en el que se muestra la app.',
    languageSystem: 'Usar el del sistema ({name})',
    startup: 'Arranque',
    overlay: 'Temporizador flotante',
    codeTracker: 'Registro de programación',
    data: 'Datos',
    theme: 'Tema',
    font: 'Fuente',
    textColor: 'Color del texto'
  },

  account: {
    title: 'Cuenta',
    username: 'Nombre de usuario',
    country: 'País',
    picture: 'Foto de perfil',
    signedInAs: 'Sesión iniciada como {email}',
    guestTitle: 'Estás usando Shiba Track sin una cuenta',
    guestBody:
      'Crea una cuenta para sincronizar tus datos entre dispositivos y aparecer en las clasificaciones.',
    usernameTaken: 'Ese nombre de usuario ya está en uso.',
    usernameEmpty: 'El nombre de usuario no puede estar vacío.',
    notSignedIn: 'No has iniciado sesión.',
    saved: 'Guardado'
  },

  home: {
    greeting: 'Bienvenido de nuevo',
    todayFocus: 'Concentración de hoy',
    tasksDone: 'Tareas completadas hoy',
    recentTimers: 'Temporizadores recientes',
    recentNotes: 'Notas recientes'
  }
}
