import { createSlice, type PayloadAction } from '@reduxjs/toolkit'
import { webroot } from '../utils/RequestUtils'
import type { FileAction, UIFile } from './types'
import type { RootState } from './store'


// Define a type for the slice state

// Define the initial state using that type
const initialState: UIFile = {
    file_name:webroot,
    mod_time: null,
    isDir : true,
    mimetype: "DIR",
    children:[],
    showChildren: true
}

export const traverseTree = (state:RootState, path:string[]) =>{
    let current_file = state
    for (let dirname of path){
        current_file  = current_file.children.find((v)=>v.file_name === dirname)
        if (!current_file){
            return undefined
        }
    }
    return current_file
}


export const fileSlice = createSlice({
  name: 'fileSlice',
  initialState,
  reducers: {
    delFile: (state:UIFile, action:PayloadAction<FileAction>) => {
        const file : UIFile = traverseTree(state, action.payload.path)
        if (!file){
            return
        }
        file.children = file.children.filter((child)=>child.file_name===action.payload.filename)
    },
    add: (state:UIFile, action:PayloadAction<FileAction>) => {

        const file : UIFile = traverseTree(state, action.payload.path)
        if (!file){
            return
        }
        file.children = action.payload.files.map((f)=> {return { ...f, children:[], showChildren:false } })
    },
    rename: (state:UIFile, action:PayloadAction<FileAction>) => {
        const file : UIFile = traverseTree(state, action.payload.path)
        if (!file){
            return
        }
        file.mod_time = action.payload.mod_time
        file.file_name = action.payload.filename
    },
    toggle: (state:UIFile, action:PayloadAction<FileAction>) =>{
        const file : UIFile = traverseTree(state, action.payload.path)
        if (!file){
            return
        }
        file.showChildren = !file.showChildren
    }
  }
});


export const { add, delFile,toggle,rename } = fileSlice.actions

export default fileSlice.reducer
