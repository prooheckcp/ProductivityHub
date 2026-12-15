export function useEffect(): void {}
export function useState<T>(v: T): [T, (n: T) => void] {
  return [v, () => {}]
}
