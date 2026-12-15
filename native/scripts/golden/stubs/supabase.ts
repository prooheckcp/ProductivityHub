import { G } from './state'
export const supabase = {
  from(table: string) {
    return {
      upsert: async (rows: unknown[]) => {
        G.upserts.push({ table, rows: rows as unknown[] })
        return { error: null }
      }
    }
  }
}
