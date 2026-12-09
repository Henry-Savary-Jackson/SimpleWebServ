import { useContext } from "react";
import { FileModalContext } from "../providers/AddFileModalProvider";

export default function useFileModal(){
    return useContext(FileModalContext)
}
