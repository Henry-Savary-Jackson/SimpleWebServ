import { createSlice, type PayloadAction } from '@reduxjs/toolkit'
import { webroot } from '../utils/RequestUtils'
import type { FileAction, UIFile } from './types'
import type { RootState } from './store'


// Define a type for the slice state

// Define the initial state using that type
const initialState: UIFile = {
    file_name: webroot,
    mod_time: null,
    isDir: true,
    mimetype: "DIR",
    children: [],
    showChildren: true
}

export const traverseTree = (state: RootState, path: string[]) => {
    let current_file = state
    for (let dirname of path) {
        current_file = current_file.children.find((v) => v.file_name === dirname)
        if (!current_file) {
            return undefined
        }
    }
    return current_file
}


export const fileSlice = createSlice({
    name: 'fileSlice',
    initialState,
    reducers: {
        delFile: (state: UIFile, action: PayloadAction<FileAction>) => {
            const file: UIFile = traverseTree(state, action.payload.path.slice(0, -1))
            if (!file) {
                return
            }
            file.children = file.children.filter((child) => child.file_name !== action.payload.filename)
        },
        add: (state: UIFile, action: PayloadAction<FileAction>) => {

            const file: UIFile = traverseTree(state, action.payload.path)
            if (!file) {
                return
            }
            const child_names = file.children.map((f) => f.file_name)
            const file_names = action.payload.files.map((f)=>f.file_name)

            // update old
            const exisiting = file.children.map((f) => {
                if (file_names.includes(f.file_name)){
                    const new_file = action.payload.files.find((c) => c.file_name === f.file_name)
                    return {  ...f,...new_file }
                }
                return f
            })
            const newFiles = action.payload.files.filter((f) => !child_names.includes(f.file_name)).map((f) => {
                return { ...f, children: [], showChildren: false }
            })
            // add new

            file.children = [...exisiting, ...newFiles]
        },
        rename: (state: UIFile, action: PayloadAction<FileAction>) => {
            const file: UIFile = traverseTree(state, action.payload.path)
            if (!file) {
                return
            }
            file.mod_time = action.payload.mod_time
            file.file_name = action.payload.filename
        },
        toggle: (state: UIFile, action: PayloadAction<FileAction>) => {
            const file: UIFile = traverseTree(state, action.payload.path)
            if (!file) {
                return
            }
            file.showChildren = !file.showChildren
        }
    }
});


export const { add, delFile, toggle, rename } = fileSlice.actions

export default fileSlice.reducer
