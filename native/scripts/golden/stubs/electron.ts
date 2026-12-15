import { record } from './state'
export class Notification {
  title: string
  body: string
  constructor(opts: { title: string; body: string }) {
    this.title = opts.title
    this.body = opts.body
  }
  static isSupported(): boolean {
    return true
  }
  show(): void {
    record({ kind: 'Notify', title: this.title, body: this.body })
  }
}
let beepDepth = 0
export const shell = {
  // ringAlert() beeps once synchronously and twice from setTimeout; only the
  // synchronous one is recorded (the logging flag is off by the time the
  // timeouts fire).
  beep(): void {
    beepDepth++
    record({ kind: 'RingAlert' })
  }
}
export const app = { getPath: (): string => '/nonexistent', isPackaged: false }
export const BrowserWindow = class {}
export type WebContents = unknown
void beepDepth
