// spawn() fake: only `mdls` is ever run by the code under test (appCategory).
import { EventEmitter } from 'node:events'
import { G } from './state'
export function spawn(command: string, args: string[]): EventEmitter & { stdout: EventEmitter } {
  const child = new EventEmitter() as EventEmitter & { stdout: EventEmitter }
  child.stdout = new EventEmitter()
  const target = args[args.length - 1]
  setImmediate(() => {
    const out = command === 'mdls' ? G.mdls[target] : undefined
    if (out === undefined || out === null) {
      child.emit('close', 1)
    } else {
      child.stdout.emit('data', Buffer.from(out))
      child.emit('close', 0)
    }
  })
  return child
}
