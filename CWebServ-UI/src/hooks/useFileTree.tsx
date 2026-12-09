import { useContext } from "react";
import { FileTreeContext } from "../providers/FileTreeProvider";

export default function useFileTree(){
    return useContext(FileTreeContext);
}
