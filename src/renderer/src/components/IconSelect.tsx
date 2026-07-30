import { useEffect, useLayoutEffect, useRef, useState } from 'react'
import { createPortal } from 'react-dom'
import type { JSX } from 'react'
import { ChevronDownIcon } from './icons'
import './IconSelect.css'

export type IconOption = {
  value: string
  label: string
  /** Bundled image URL (e.g. a language icon). Takes precedence over emoji. */
  iconUrl?: string | null
  /** Emoji glyph (e.g. a country flag) used when there's no iconUrl. */
  emoji?: string | null
}

type IconSelectProps = {
  value: string
  options: IconOption[]
  onChange: (value: string) => void
  disabled?: boolean
  placeholder?: string
  ariaLabel?: string
}

function OptionGlyph({ option }: { option: IconOption }): JSX.Element | null {
  if (option.iconUrl) return <img className="icon-select__icon" src={option.iconUrl} alt="" />
  if (option.emoji) return <span className="icon-select__emoji">{option.emoji}</span>
  return null
}

// A native <select> can't render images in its options, so this is a custom
// dropdown that shows a per-option icon (bundled image or emoji) both on the
// trigger and in the list. The menu is rendered in a portal with fixed
// positioning so it's never clipped or covered by the cards it sits inside.
export default function IconSelect({
  value,
  options,
  onChange,
  disabled,
  placeholder,
  ariaLabel
}: IconSelectProps): JSX.Element {
  const [open, setOpen] = useState(false)
  const [rect, setRect] = useState<{ left: number; top: number; width: number } | null>(null)
  const triggerRef = useRef<HTMLButtonElement | null>(null)
  const menuRef = useRef<HTMLUListElement | null>(null)
  const selected = options.find((o) => o.value === value) ?? null

  function reposition(): void {
    const el = triggerRef.current
    if (!el) return
    const r = el.getBoundingClientRect()
    setRect({ left: r.left, top: r.bottom + 4, width: r.width })
  }

  useLayoutEffect(() => {
    if (open) reposition()
  }, [open])

  useEffect(() => {
    if (!open) return
    function onDocMouseDown(event: MouseEvent): void {
      const t = event.target as Node
      if (triggerRef.current?.contains(t) || menuRef.current?.contains(t)) return
      setOpen(false)
    }
    function onKey(event: KeyboardEvent): void {
      if (event.key === 'Escape') setOpen(false)
    }
    // An *outside* scroll/resize detaches the fixed menu from its trigger, so
    // close. But this listener is registered in capture phase on window, which
    // also receives scroll events from the menu's own scrollable list — without
    // this guard, wheeling over a long list closed it instantly and the
    // scrollbar was unusable.
    function onScrollOrResize(event: Event): void {
      const target = event.target
      if (target instanceof Node && menuRef.current?.contains(target)) return
      setOpen(false)
    }
    document.addEventListener('mousedown', onDocMouseDown)
    document.addEventListener('keydown', onKey)
    window.addEventListener('resize', onScrollOrResize)
    window.addEventListener('scroll', onScrollOrResize, true)
    return () => {
      document.removeEventListener('mousedown', onDocMouseDown)
      document.removeEventListener('keydown', onKey)
      window.removeEventListener('resize', onScrollOrResize)
      window.removeEventListener('scroll', onScrollOrResize, true)
    }
  }, [open])

  return (
    <div className="icon-select">
      <button
        ref={triggerRef}
        type="button"
        className="icon-select__trigger"
        onClick={() => !disabled && setOpen((v) => !v)}
        disabled={disabled}
        aria-haspopup="listbox"
        aria-expanded={open}
        aria-label={ariaLabel}
      >
        {selected && <OptionGlyph option={selected} />}
        <span className="icon-select__label">{selected ? selected.label : placeholder ?? 'Select…'}</span>
        <ChevronDownIcon size={14} />
      </button>

      {open &&
        rect &&
        createPortal(
          <ul
            ref={menuRef}
            className="icon-select__menu"
            role="listbox"
            style={{ position: 'fixed', left: rect.left, top: rect.top, width: rect.width }}
          >
            {options.map((option) => (
              <li key={option.value}>
                <button
                  type="button"
                  role="option"
                  aria-selected={option.value === value}
                  className={'icon-select__option' + (option.value === value ? ' icon-select__option--active' : '')}
                  onClick={() => {
                    onChange(option.value)
                    setOpen(false)
                  }}
                >
                  <OptionGlyph option={option} />
                  <span className="icon-select__label">{option.label}</span>
                </button>
              </li>
            ))}
          </ul>,
          document.body
        )}
    </div>
  )
}
